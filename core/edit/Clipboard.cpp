#include "edit/Clipboard.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>

#include "io/Json.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"

namespace ppucconfig::edit {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

constexpr const char* kFormat = "ppuc-config-components";

std::string parentOf(const Component& component)
{
    const std::string_view key = model::kindInfo(component.kind).parentKey;
    const Value* parent = key.empty() ? nullptr : component.fields.find(key);
    return parent && parent->isString() ? parent->text() : std::string();
}

// The kind a component of this kind belongs to.
std::optional<ComponentKind> parentKind(ComponentKind kind)
{
    const model::KindInfo& info = model::kindInfo(kind);
    for (const model::ReferenceKey& reference : info.references) {
        if (reference.key == info.parentKey) {
            return reference.target;
        }
    }
    return std::nullopt;
}

// Where something of the kind goes when the target is chosen: the target, or what it belongs
// to, or what that belongs to.
std::string parentFor(const Game& game, ComponentKind kind, const std::string& targetId)
{
    const std::optional<ComponentKind> wanted = parentKind(kind);
    const Component* candidate = game.find(targetId);
    for (int depth = 0; wanted && candidate && depth < 3; ++depth) {
        // A string on the PPUC/CPU chosen: the copy goes there too.
        if (kind == ComponentKind::LedString && model::isOnCpu(game, *candidate)) {
            return game.game().id;
        }
        if (candidate->kind == *wanted) {
            return candidate->id;
        }
        candidate = game.find(parentOf(*candidate));
    }
    return {};
}

bool numberTaken(const Game& game, ComponentKind kind, int64_t number, const std::string& except)
{
    for (const Component* other : game.ofKind(kind)) {
        if (other->id != except && model::intField(other->fields, "number", -1) == number) {
            return true;
        }
    }
    return false;
}

// Another device of the same parent at the same place: a connector of the board, a position of
// the string or the matrix.
bool placeTaken(const Game& game, const Component& component, const char* key)
{
    const std::string parent = parentOf(component);
    const int64_t place = model::intField(component.fields, key, -1);
    for (const Component& other : game.components()) {
        if (other.id == component.id || parentOf(other) != parent || !other.fields.find(key)) {
            continue;
        }
        // On a board, switches, outputs and LED strings share the connectors.
        const bool sharesPlaces =
            other.kind == component.kind ||
            (component.fields.find("board") && other.fields.find("board") &&
             (other.kind == ComponentKind::Switch || other.kind == ComponentKind::Output ||
              other.kind == ComponentKind::LedString));
        if (sharesPlaces && model::intField(other.fields, key, -2) == place) {
            return true;
        }
    }
    return false;
}

} // namespace

std::string copyComponents(const Game& game, const std::vector<std::string>& ids)
{
    // The parts and, as long as there are more, what belongs to them; in the game's order, so
    // that a part comes before what belongs to it.
    std::set<std::string> chosen(ids.begin(), ids.end());
    for (bool grew = true; grew;) {
        grew = false;
        for (const Component& component : game.components()) {
            if (!chosen.count(component.id) && chosen.count(parentOf(component))) {
                chosen.insert(component.id);
                grew = true;
            }
        }
    }
    Value components = Value::list();
    std::vector<const Component*> ordered;
    for (const Component& component : game.components()) {
        if (chosen.count(component.id)) {
            ordered.push_back(&component);
        }
    }
    // Parents first, whatever the project's order.
    std::stable_sort(ordered.begin(), ordered.end(), [&](const Component* a, const Component* b) {
        auto depth = [&](const Component* c) {
            int d = 0;
            for (const Component* p = c; p && chosen.count(parentOf(*p)); p = game.find(parentOf(*p))) {
                ++d;
            }
            return d;
        };
        return depth(a) < depth(b);
    });
    for (const Component* component : ordered) {
        Value entry = Value::map();
        entry.set("kind", Value::string(std::string(model::kindName(component->kind))));
        entry.set("id", Value::string(component->id));
        entry.set("fields", component->fields);
        if (!component->attachments.empty()) {
            Value attachments = Value::map();
            for (const auto& [name, text] : component->attachments) {
                attachments.set(name, Value::string(text));
            }
            entry.set("attachments", std::move(attachments));
        }
        components.push(std::move(entry));
    }
    Value named = Value::list();
    for (const std::string& id : ids) {
        if (game.find(id)) {
            named.push(Value::string(id));
        }
    }
    Value document = Value::map();
    document.set("format", Value::string(kFormat));
    document.set("version", Value::integer(1));
    document.set("named", std::move(named));
    document.set("components", std::move(components));
    return io::writeJson(document);
}

bool isCopiedComponents(const std::string& text)
{
    if (text.find(kFormat) == std::string::npos) {
        return false;
    }
    const io::YamlParseResult parsed = io::parseJson(text);
    return parsed.error.empty() && model::textField(parsed.document, "format") == kFormat;
}

PasteResult pasteComponents(const Game& game, const std::string& text, const std::string& targetId)
{
    PasteResult result;
    const auto fail = [&result](text::Message message) {
        result.error = text::render(message);
        result.errorText = std::move(message);
    };
    const io::YamlParseResult parsed = io::parseJson(text);
    const Value* components = parsed.error.empty() ? parsed.document.find("components") : nullptr;
    if (model::textField(parsed.document, "format") != kFormat || !components ||
        !components->isList()) {
        fail(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "the clipboard holds no parts of a game")));
        return result;
    }

    // The copied parts and their new IDs.
    struct Copied {
        Component component;
        std::string oldId;
    };
    std::vector<Copied> copied;
    std::map<std::string, std::string> newIds;
    for (const Value& entry : components->items()) {
        const std::optional<ComponentKind> kind = model::kindFromName(model::textField(entry, "kind"));
        const Value* fields = entry.find("fields");
        if (!kind || *kind == ComponentKind::Game || !fields || !fields->isMap()) {
            continue;
        }
        Copied part;
        part.oldId = model::textField(entry, "id");
        part.component.kind = *kind;
        part.component.fields = *fields;
        if (const Value* attachments = entry.find("attachments"); attachments && attachments->isMap()) {
            for (const Value::Member& member : attachments->members()) {
                part.component.attachments[member.first] = member.second.text();
            }
        }
        newIds[part.oldId] = model::newUuid();
        copied.push_back(std::move(part));
    }
    if (copied.empty()) {
        fail(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "the clipboard holds no parts of a game")));
        return result;
    }

    Game scratch = game;
    std::set<std::string> dropped;
    for (Copied& part : copied) {
        Component& component = part.component;
        const std::string_view parentKey = model::kindInfo(component.kind).parentKey;

        // Where it goes: with what it belonged to in the copy, onto the target, or back onto
        // what it belonged to in this game.
        std::string parent;
        if (!parentKey.empty()) {
            const std::string oldParent = parentOf(component);
            if (const auto mapped = newIds.find(oldParent); mapped != newIds.end()) {
                parent = mapped->second;
            } else {
                parent = parentFor(scratch, component.kind, targetId);
                if (parent.empty() && scratch.find(oldParent)) {
                    parent = oldParent;
                }
            }
            if (parent.empty()) {
                const std::optional<ComponentKind> wanted = parentKind(component.kind);
                fail(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "choose a %1 to paste the %2 onto"),
                    wanted ? model::kindNoun(*wanted)
                           : text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "part")),
                    model::kindNoun(component.kind)));
                return result;
            }
        }

        // A component as addComponent() makes one here, for its place in the project and the
        // free number and place, with the copy's fields over it.
        std::string newId;
        Command added = addComponent(scratch, component.kind, parent, &newId);
        if (added.changes.size() != 1) {
            continue;
        }
        Component& made = added.changes.front().after;
        const Value fresh = made.fields;
        made.id = newIds[part.oldId];
        made.fields = component.fields;
        made.attachments = component.attachments;
        if (!parentKey.empty()) {
            made.fields.set(parentKey, Value::string(parent));
        }

        // References: among the copy they follow it; outside it they stay where this game
        // has the part.
        for (const model::ReferenceKey& reference : model::kindInfo(made.kind).references) {
            if (reference.key == parentKey) {
                continue;
            }
            Value* field = made.fields.find(reference.key);
            if (!field) {
                continue;
            }
            auto mappedOrKept = [&](const Value& item) -> std::optional<Value> {
                if (!item.isString()) {
                    return item;
                }
                if (const auto mapped = newIds.find(item.text()); mapped != newIds.end()) {
                    return Value::string(mapped->second);
                }
                if (scratch.find(item.text())) {
                    return item;
                }
                dropped.insert(std::string(model::kindName(made.kind)) + "." +
                               std::string(reference.key));
                return std::nullopt;
            };
            if (reference.list && field->isList()) {
                Value items = Value::list();
                for (const Value& item : field->items()) {
                    if (std::optional<Value> kept = mappedOrKept(item)) {
                        items.push(std::move(*kept));
                    }
                }
                *field = std::move(items);
            } else if (std::optional<Value> kept = mappedOrKept(*field)) {
                *field = std::move(*kept);
            } else if (reference.key == "fastFlipSwitch") {
                // ppuc reads an output's fastFlipSwitch always; 0 is none.
                *field = Value::integer(0);
            } else {
                made.fields.remove(reference.key);
            }
        }

        // What has to differ from what is there: the number, the place, a rule's file.
        if (made.fields.find("number") && fresh.find("number") &&
            numberTaken(scratch, made.kind, model::intField(made.fields, "number", -1), made.id)) {
            made.fields.set("number", *fresh.find("number"));
        }
        for (const char* key : {"port", "ledNumber"}) {
            if (made.fields.find(key) && fresh.find(key) && placeTaken(scratch, made, key)) {
                made.fields.set(key, *fresh.find(key));
            }
        }
        if (made.kind == ComponentKind::Rule || made.kind == ComponentKind::Slide) {
            made.fields.remove("file");
            if (const Value* weight = fresh.find("weight")) {
                made.fields.set("weight", *weight);
            }
        }
        if (made.kind == ComponentKind::Slide) {
            const std::string image = model::textField(made.fields, "image");
            const bool present =
                image.empty() ||
                std::any_of(scratch.assets().begin(), scratch.assets().end(), [&](const model::Asset& a) {
                    return a.path == std::string(runtime::kSlidesFolder) + "/" + image;
                });
            if (!present) {
                text::add(result.notes, result.noteTexts,
                          text::message(QT_TRANSLATE_NOOP(
                                            "ppucconfig::core",
                                            "the slide's picture %1 is not in this game; add it "
                                            "on the slide"),
                                        image));
            }
        }

        applyChanges(scratch, added, false);
        result.command.changes.push_back(std::move(added.changes.front()));
    }
    for (const Value& id : parsed.document.find("named") && parsed.document.find("named")->isList()
                               ? parsed.document.find("named")->items()
                               : std::vector<Value>()) {
        if (const auto mapped = newIds.find(id.text()); mapped != newIds.end()) {
            result.newIds.push_back(mapped->second);
        }
    }
    for (const std::string& reference : dropped) {
        text::add(
            result.notes, result.noteTexts,
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                            "%1: a part it named is not in this game; left out"),
                          reference));
    }
    result.command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Paste %1"),
                                          result.command.changes.size()));
    return result;
}

} // namespace ppucconfig::edit
