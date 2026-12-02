#include "edit/VariantImport.h"

#include <algorithm>
#include <map>
#include <set>

#include "model/Schema.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

namespace ppucconfig::edit {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

// At most this many differences are listed one by one.
constexpr std::size_t kMaxDifferences = 40;

// The wiring of a game: io-boards.yaml of its default variant, without what is a game's.
Value wiringOf(const Game& game)
{
    Value document = runtime::ioBoardsDocument(game);
    document.remove("dipSwitches");
    for (const std::string& key : runtime::variantIoBoardsKeys()) {
        document.remove(key);
    }
    return document;
}

// What an entry of a section is known by: its number, else its board and connector.
std::string entryKey(const Value& entry)
{
    if (const Value* number = entry.find("number"); number && number->isScalar()) {
        return number->text();
    }
    std::string key;
    if (const Value* board = entry.find("board"); board && board->isScalar()) {
        key = "board " + board->text();
    }
    if (const Value* port = entry.find("port"); port && port->isScalar()) {
        key += (key.empty() ? "" : ", ") + std::string("connector ") + port->text();
    }
    return key;
}

std::string shown(const Value& value)
{
    if (value.isScalar()) {
        return value.text();
    }
    return value.isList() ? "[" + std::to_string(value.items().size()) + "]" : "{...}";
}

// A number for each component of a kind that has one, for following references.
std::map<std::string, int64_t> numbersOf(const Game& game)
{
    std::map<std::string, int64_t> numbers;
    for (const Component& component : game.components()) {
        if (const Value* number = component.fields.find("number"); number && number->toInteger()) {
            numbers[component.id] = *number->toInteger();
        }
    }
    return numbers;
}

} // namespace

std::vector<text::Message> compareMachines(const Game& project, const Game& imported)
{
    std::vector<text::Message> differences;
    std::size_t more = 0;
    auto add = [&](text::Message message) {
        if (differences.size() < kMaxDifferences) {
            differences.push_back(std::move(message));
        } else {
            ++more;
        }
    };
    const Value ours = wiringOf(project);
    const Value theirs = wiringOf(imported);

    // The top level's own settings: the platform, the coin door, ...
    std::set<std::string> keys;
    for (const Value* document : {&ours, &theirs}) {
        for (const Value::Member& member : document->members()) {
            if (member.second.isScalar()) {
                keys.insert(member.first);
            }
        }
    }
    for (const std::string& key : keys) {
        const Value* a = ours.find(key);
        const Value* b = theirs.find(key);
        const std::string left = a ? shown(*a) : std::string("-");
        const std::string right = b ? shown(*b) : std::string("-");
        if (left != right && key != "rom") {
            add(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is %2 in the project, %3 in the import"),
                key, left, right));
        }
    }

    // The sections of devices, entry by entry.
    for (const std::string& section : runtime::componentSections()) {
        const Value* a = ours.find(section);
        const Value* b = theirs.find(section);
        std::map<std::string, const Value*> left;
        std::map<std::string, const Value*> right;
        for (const auto& [list, into] : {std::pair{a, &left}, std::pair{b, &right}}) {
            if (list && list->isList()) {
                for (const Value& entry : list->items()) {
                    (*into)[entryKey(entry)] = &entry;
                }
            }
        }
        for (const auto& [key, entry] : left) {
            if (!right.count(key)) {
                add(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1 %2 is only in the project"), section,
                    key));
            }
        }
        for (const auto& [key, entry] : right) {
            const auto other = left.find(key);
            if (other == left.end()) {
                add(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1 %2 is only in the import"), section,
                    key));
                continue;
            }
            std::set<std::string> fields;
            for (const Value* side : {other->second, entry}) {
                for (const Value::Member& member : side->members()) {
                    fields.insert(member.first);
                }
            }
            for (const std::string& field : fields) {
                const Value* x = other->second->find(field);
                const Value* y = entry->find(field);
                if (x && y && *x == *y) {
                    continue;
                }
                if (x && y && x->isScalar() && y->isScalar()) {
                    add(text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                        "%1 %2: %3 is %4 in the project, %5 in "
                                                        "the import"),
                                      section, key, field, x->text(), y->text()));
                } else {
                    add(text::message(
                        QT_TRANSLATE_NOOP("ppucconfig::core", "%1 %2: %3 differs"), section, key,
                        field));
                }
            }
        }
    }
    if (more > 0) {
        differences.push_back(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "and %1 more differences"), more));
    }
    return differences;
}

VariantImport importAsVariant(const Game& project, const Game& imported)
{
    VariantImport result;
    result.differences = compareMachines(project, imported);

    // The import's devices to the project's with the same kind and number.
    const std::map<std::string, int64_t> theirNumbers = numbersOf(imported);
    std::map<std::pair<ComponentKind, int64_t>, std::string> ourIds;
    for (const Component& component : project.components()) {
        if (const Value* number = component.fields.find("number"); number && number->toInteger()) {
            ourIds.emplace(std::pair{component.kind, *number->toInteger()}, component.id);
        }
    }
    auto follow = [&](const Value& item) -> Value {
        if (!item.isString()) {
            return item;
        }
        const Component* theirs = imported.find(item.text());
        const auto number = theirNumbers.find(item.text());
        if (!theirs || number == theirNumbers.end()) {
            return item;
        }
        if (const auto ours = ourIds.find({theirs->kind, number->second}); ours != ourIds.end()) {
            return Value::string(ours->second);
        }
        return Value::integer(number->second);
    };

    std::size_t index = project.components().size();
    for (const Component* variant : runtime::variants(imported)) {
        if (!imported.isActive(*variant)) {
            continue;
        }
        Component added = *variant;
        added.id = model::newUuid();
        added.change = {};
        if (model::textField(added.fields, "title").empty() && imported.title() != project.title()) {
            added.fields.set("title", Value::string(imported.title()));
        }
        for (const runtime::GameBlockReference& reference : runtime::gameBlockReferences()) {
            Value* root = added.fields.find(reference.root);
            if (!root) {
                continue;
            }
            runtime::forEachReference(*root, reference, [&](Value& parent, const std::string& key,
                                                            const std::string&) {
                Value& field = *parent.find(key);
                if (field.isList()) {
                    for (Value& item : field.items()) {
                        item = follow(item);
                    }
                } else {
                    field = follow(field);
                }
            });
        }
        if (result.variantId.empty()) {
            result.variantId = added.id;
        }
        const std::string variantId = added.id;
        result.command.changes.push_back({Change::Type::Insert, index++, {}, std::move(added)});

        // The files of its game folder the project's machine does not have (its ROM, its packs,
        // its scoreboard) are this variant's own.
        const Game resolved = runtime::resolveVariant(imported, variant->id);
        for (const model::Asset& asset : resolved.assets()) {
            if (model::isProjectMedia(asset.path)) {
                continue;
            }
            const bool machineHas =
                std::any_of(project.assets().begin(), project.assets().end(),
                            [&](const model::Asset& ours) { return ours.path == asset.path; });
            if (!machineHas) {
                model::Asset own = asset;
                own.path = runtime::variantFilesPrefix(variantId) + asset.path;
                result.command.assets.push_back({own.path, std::nullopt, own});
            }
        }

        // Its DIP switches and the rules that run in it.
        for (const Component& component : imported.components()) {
            const bool dip = component.kind == ComponentKind::DipSwitch &&
                             runtime::inVariant(component, variant->id);
            const bool rule = component.kind == ComponentKind::Rule &&
                              runtime::ruleRunsIn(imported, component, variant->id);
            if (!dip && !rule) {
                continue;
            }
            Component copy = component;
            copy.id = model::newUuid();
            copy.change = {};
            if (dip) {
                copy.fields.set("variant", Value::string(variantId));
            } else {
                Value variants = Value::list();
                variants.push(Value::string(variantId));
                copy.fields.set("variants", std::move(variants));
                copy.fields.set("role", Value::string(runtime::ruleRole(component)));
            }
            result.command.changes.push_back({Change::Type::Insert, index++, {}, std::move(copy)});
        }
    }

    if (const std::size_t slides = imported.ofKind(ComponentKind::Slide).size(); slides > 0) {
        result.notes.push_back(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core",
                              "%1 slide(s) of the import were not taken over: the slides are "
                              "the machine's"),
            slides));
    }
    result.command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add variant %1"),
                                          imported.title()));
    return result;
}

} // namespace ppucconfig::edit
