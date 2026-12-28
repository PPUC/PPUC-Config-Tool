#include "edit/History.h"

#include <algorithm>
#include <map>
#include <set>

#include "edit/Clipboard.h"
#include "model/Coils.h"
#include "model/LampMatrix.h"
#include "model/Lamps.h"
#include "model/Platforms.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"

namespace ppucconfig::edit {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

std::optional<std::size_t> indexOf(const Game& game, const std::string& id)
{
    const std::vector<Component>& components = game.components();
    for (std::size_t i = 0; i < components.size(); ++i) {
        if (components[i].id == id) {
            return i;
        }
    }
    return std::nullopt;
}

Component& at(Game& game, std::size_t index)
{
    return index == kGameIndex ? game.game() : game.components()[index];
}

// A change of one component, from what it is to what `edit` makes of it; empty when nothing
// changes.
template <typename Edit>
Command replaceWith(const Game& game, const std::string& id, text::Message label,
                    std::string mergeKey, Edit edit)
{
    Command command;
    if (!label.empty()) {
        command.setLabel(std::move(label));
    }
    command.mergeKey = std::move(mergeKey);
    std::size_t index = kGameIndex;
    if (game.game().id != id) {
        const std::optional<std::size_t> found = indexOf(game, id);
        if (!found) {
            return command;
        }
        index = *found;
    }
    const Component& before = index == kGameIndex ? game.game() : game.components()[index];
    Component after = before;
    edit(after);
    if (after.fields == before.fields && after.attachments == before.attachments) {
        return command;
    }
    command.changes.push_back({Change::Type::Replace, index, before, std::move(after)});
    return command;
}

// A lamp of the matrix whose number changes moves to the place the new one says.
void followNumber(const Game& game, Component& after)
{
    const Component* before =
        after.kind == ComponentKind::MatrixLamp ? game.find(after.id) : nullptr;
    if (before && model::intField(before->fields, "number") !=
                      model::intField(after.fields, "number")) {
        model::followLampNumber(game, *before, game, after);
    }
}

// The lamps of a matrix whose rows or columns change, where their numbers put them then: a position
// counts both.
void addFollowingLamps(const Game& game, const std::string& matrixId, Command& command)
{
    if (command.isEmpty()) {
        return;
    }
    Game now = game;
    applyChanges(now, command, false);
    for (const Component* lamp : game.childrenOf(matrixId, ComponentKind::MatrixLamp)) {
        Command moved = replaceWith(game, lamp->id, {}, {}, [&](Component& component) {
            model::followLampNumber(game, *lamp, now, component);
        });
        for (Change& change : moved.changes) {
            command.changes.push_back(std::move(change));
        }
    }
}

} // namespace

void applyChanges(Game& game, const Command& command, bool undo)
{
    std::vector<Component>& components = game.components();
    auto applyOne = [&](const Change& change, bool backwards) {
        const auto position = components.begin() + static_cast<std::ptrdiff_t>(change.index);
        switch (change.type) {
        case Change::Type::Replace:
            at(game, change.index) = backwards ? change.before : change.after;
            break;
        case Change::Type::Insert:
            if (backwards) {
                components.erase(position);
            } else {
                components.insert(position, change.after);
            }
            break;
        case Change::Type::Erase:
            if (backwards) {
                components.insert(position, change.before);
            } else {
                components.erase(position);
            }
            break;
        }
    };
    std::vector<model::Asset>& assets = game.assets();
    auto applyAsset = [&](const AssetChange& change, bool backwards) {
        assets.erase(std::remove_if(assets.begin(), assets.end(),
                                    [&](const model::Asset& asset) {
                                        return asset.path == change.path;
                                    }),
                     assets.end());
        const std::optional<model::Asset>& now = backwards ? change.before : change.after;
        if (now) {
            assets.push_back(*now);
        }
    };
    if (undo) {
        for (auto it = command.assets.rbegin(); it != command.assets.rend(); ++it) {
            applyAsset(*it, true);
        }
        for (auto it = command.changes.rbegin(); it != command.changes.rend(); ++it) {
            applyOne(*it, true);
        }
    } else {
        for (const Change& change : command.changes) {
            applyOne(change, false);
        }
        for (const AssetChange& change : command.assets) {
            applyAsset(change, false);
        }
    }
}

void History::apply(Game& game, Command command)
{
    if (command.isEmpty()) {
        return;
    }
    applyChanges(game, command, false);
    m_undone.clear();
    if (m_savedAt && *m_savedAt > m_done.size()) {
        m_savedAt.reset();
    }
    // One step with the previous one: the same field again, not across a save.
    if (!command.mergeKey.empty() && !m_done.empty() && m_done.back().mergeKey == command.mergeKey &&
        m_savedAt != m_done.size() && m_done.back().changes.size() == 1 &&
        command.changes.size() == 1 &&
        m_done.back().changes.front().type == Change::Type::Replace &&
        command.changes.front().type == Change::Type::Replace &&
        m_done.back().changes.front().index == command.changes.front().index) {
        m_done.back().changes.front().after = std::move(command.changes.front().after);
        return;
    }
    m_done.push_back(std::move(command));
}

void History::undo(Game& game)
{
    if (m_done.empty()) {
        return;
    }
    applyChanges(game, m_done.back(), true);
    m_undone.push_back(std::move(m_done.back()));
    m_done.pop_back();
}

void History::redo(Game& game)
{
    if (m_undone.empty()) {
        return;
    }
    applyChanges(game, m_undone.back(), false);
    m_done.push_back(std::move(m_undone.back()));
    m_undone.pop_back();
}

void Command::setLabel(text::Message text)
{
    label = text::render(text);
    labelText = std::move(text);
}

text::Message History::undoLabelText() const
{
    return m_done.empty() ? text::Message() : m_done.back().labelText;
}

text::Message History::redoLabelText() const
{
    return m_undone.empty() ? text::Message() : m_undone.back().labelText;
}

std::string History::undoLabel() const
{
    return m_done.empty() ? std::string() : m_done.back().label;
}

std::string History::redoLabel() const
{
    return m_undone.empty() ? std::string() : m_undone.back().label;
}

void History::markSaved()
{
    m_savedAt = m_done.size();
}

bool History::isModified() const
{
    return m_savedAt != m_done.size();
}

void History::clear(bool modified)
{
    m_done.clear();
    m_undone.clear();
    if (modified) {
        m_savedAt.reset();
    } else {
        m_savedAt = 0;
    }
}

Command setField(const Game& game, const std::string& id, std::string_view path,
                 std::optional<Value> value)
{
    const std::string key(path);
    Command command = replaceWith(
        game, id, text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Change %1"), key),
        id + "/" + key,
        [&](Component& component) {
            model::setFieldAt(component.fields, key, std::move(value));
            // A coil its switch now fires for a kick (a sling, a jet) gets the cool-down the
            // board would fall back to, proposed in the form and undone with the switch.
            if (key == "fastFlipSwitch" && component.kind == ComponentKind::Output &&
                model::isKick(component.fields) &&
                model::intField(component.fields, "coolDownTime") <= 0) {
                component.fields.set("coolDownTime",
                                     Value::integer(model::kProposedKickCoolDownMs));
            }
            // The numbers a platform fixes follow it, where they were the old platform's or none.
            if (key == "ioBoards.platform" && component.kind == ComponentKind::Game) {
                const Value* before = model::fieldAt(game.game().fields, key);
                model::followPlatform(component.fields, before && before->isScalar()
                                                            ? before->text()
                                                            : std::string());
            }
            if (key == "number") {
                followNumber(game, component);
            }
            // The number was a coil's or a lamp's. The first GI string is the one every machine
            // has.
            if (key == "type" && model::isGiOutput(component)) {
                const int64_t string = model::intField(component.fields, "number");
                const Component* before = game.find(id);
                if ((before && !model::isGiOutput(*before)) || string < 1 ||
                    string > model::kGiStrings) {
                    component.fields.set("number", Value::integer(1));
                }
            }
            // Onto the PPUC/CPU or off it: the port of the one is never one of the other.
            if (key == "board" && component.kind == ComponentKind::LedString) {
                const Component* before = game.find(id);
                const std::string target = model::textField(component.fields, "board");
                if (before && model::isOnCpu(game, *before) != (target == game.game().id)) {
                    const Value fresh = model::newFields(game, ComponentKind::LedString, target);
                    if (const Value* port = fresh.find("port")) {
                        component.fields.set("port", *port);
                    } else {
                        component.fields.remove("port");
                    }
                }
            }
        });
    if (key == "rows" || key == "columns") {
        addFollowingLamps(game, id, command);
    }
    return command;
}

Command setFields(const Game& game, const std::string& id,
                  const std::vector<std::pair<std::string, std::optional<Value>>>& values)
{
    std::string keys;
    for (const auto& [key, value] : values) {
        keys += (keys.empty() ? "" : ",") + key;
    }
    return replaceWith(game, id, text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Change %1"), keys),
                       id + "/" + keys, [&](Component& component) {
                           for (const auto& [key, value] : values) {
                               model::setFieldAt(component.fields, key, value);
                           }
                           followNumber(game, component);
                       });
}

Command setAttachment(const Game& game, const std::string& id, const std::string& name,
                      const std::string& text)
{
    return replaceWith(
        game, id, text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Edit %1"), name),
        id + "/" + name, [&](Component& component) { component.attachments[name] = text; });
}

Command setAttachments(const Game& game, const std::string& id,
                       const std::vector<std::pair<std::string, std::string>>& texts,
                       text::Message label, std::string mergeKey)
{
    return replaceWith(game, id, std::move(label), std::move(mergeKey), [&](Component& component) {
        for (const auto& [name, text] : texts) {
            component.attachments[name] = text;
        }
    });
}

Command useBlocks(const Game& game, const std::string& id)
{
    return replaceWith(game, id,
                       text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Build with blocks")),
                       std::string(), [](Component& component) {
                           component.fields.set("editorMode", value::Value::string("blockly"));
                           if (component.attachments.count("blockly.json") == 0) {
                               component.attachments["blockly.json"] = "{}";
                           }
                       });
}

Command addComponent(const Game& game, ComponentKind kind, const std::string& parentId,
                     std::string* newId)
{
    Component component;
    component.kind = kind;
    component.id = model::newUuid();
    component.fields = model::newFields(game, kind, parentId);
    if (newId) {
        *newId = component.id;
    }
    // After the last of its kind, so that the project keeps kinds together as an import does.
    std::size_t index = game.components().size();
    for (std::size_t i = game.components().size(); i > 0; --i) {
        if (game.components()[i - 1].kind == kind) {
            index = i;
            break;
        }
    }
    Command command;
    command.setLabel(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add %1"), model::kindNoun(kind)));
    command.changes.push_back({Change::Type::Insert, index, {}, std::move(component)});
    return command;
}

Command removeComponent(const Game& game, const std::string& id)
{
    Command command;
    const Component* target = game.find(id);
    if (!target || target->kind == ComponentKind::Game) {
        return command;
    }
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Delete %1"),
                                   model::kindNoun(target->kind)));

    // The component and everything that belongs to it, however deep (a board's LED string's
    // LEDs).
    std::set<std::string> removed = {id};
    for (bool grew = true; grew;) {
        grew = false;
        for (const Component& component : game.components()) {
            const std::string_view parentKey = model::kindInfo(component.kind).parentKey;
            const Value* parent = parentKey.empty() ? nullptr : component.fields.find(parentKey);
            if (parent && parent->isString() && removed.count(parent->text()) &&
                removed.insert(component.id).second) {
                grew = true;
            }
        }
    }

    // References to them in what stays: lists lose the item, a single reference elsewhere becomes
    // none. The parent reference of something that stays cannot name a removed component.
    auto cleaned = [&](Component& component) {
        bool changed = false;
        for (const model::ReferenceKey& reference : model::kindInfo(component.kind).references) {
            Value* field = component.fields.find(reference.key);
            if (!field || reference.key == model::kindInfo(component.kind).parentKey) {
                continue;
            }
            if (field->isList()) {
                auto& items = field->items();
                const std::size_t size = items.size();
                items.erase(std::remove_if(items.begin(), items.end(),
                                           [&](const Value& item) {
                                               return item.isString() && removed.count(item.text());
                                           }),
                            items.end());
                changed = changed || items.size() != size;
            } else if (field->isString() && removed.count(field->text())) {
                *field = Value::integer(0);
                changed = true;
            }
        }
        return changed;
    };
    // game.yaml's lists of switches lose the removed ones too, as do the switch groups; a name
    // for a removed device goes. In the game's fields and in every variant's, which are keyed
    // the same (runtime/Variants.h).
    auto cleanedBlocks = [&](Value& fields) {
    bool gameChanged = false;
    for (const runtime::GameBlockReference& reference : runtime::gameBlockReferences()) {
        Value* root = fields.find(reference.root);
        const bool wildcard =
            std::find(reference.path.begin(), reference.path.end(), "*") != reference.path.end();
        if (!root || (!reference.list && !wildcard)) {
            continue;
        }
        runtime::forEachReference(*root, reference, [&](Value& parent, const std::string& key,
                                                        const std::string&) {
            Value& field = *parent.find(key);
            if (reference.list && field.isList()) {
                auto& items = field.items();
                const std::size_t size = items.size();
                items.erase(std::remove_if(items.begin(), items.end(),
                                           [&](const Value& item) {
                                               return item.isString() && removed.count(item.text());
                                           }),
                            items.end());
                gameChanged = gameChanged || items.size() != size;
            } else if (field.isString() && removed.count(field.text())) {
                parent.remove(key);
                gameChanged = true;
            }
        });
    }
    return gameChanged;
    };
    for (std::size_t i = 0; i < game.components().size(); ++i) {
        const Component& component = game.components()[i];
        if (removed.count(component.id)) {
            continue;
        }
        Component after = component;
        bool changed = cleaned(after);
        if (component.kind == ComponentKind::Variant) {
            changed = cleanedBlocks(after.fields) || changed;
        }
        if (changed) {
            command.changes.push_back({Change::Type::Replace, i, component, std::move(after)});
        }
    }
    Component game_after = game.game();
    if (cleanedBlocks(game_after.fields)) {
        command.changes.push_back({Change::Type::Replace, kGameIndex, game.game(), game_after});
    }

    // Erased from the back, so that every index is still right when its turn comes.
    for (std::size_t i = game.components().size(); i > 0; --i) {
        const Component& component = game.components()[i - 1];
        if (removed.count(component.id)) {
            command.changes.push_back({Change::Type::Erase, i - 1, component, {}});
        }
    }
    return command;
}

Command setFieldOfAll(const Game& game, const std::vector<std::string>& ids, std::string_view path,
                      std::optional<Value> value)
{
    const std::string key(path);
    Command command;
    for (const std::string& id : ids) {
        Command one = replaceWith(game, id, {}, {}, [&](Component& component) {
            model::setFieldAt(component.fields, key, value);
        });
        for (Change& change : one.changes) {
            command.changes.push_back(std::move(change));
        }
    }
    command.setLabel(command.changes.size() == 1
                         ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Change %1"), key)
                         : text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Change %1 of %2"),
                                         key, command.changes.size()));
    return command;
}

Command renumber(const Game& game, const std::vector<std::string>& ids, int64_t first,
                 int64_t step)
{
    Command command;
    int64_t number = first;
    for (const std::string& id : ids) {
        Command one = replaceWith(game, id, {}, {}, [&](Component& component) {
            component.fields.set("number", Value::integer(number));
            followNumber(game, component);
        });
        number += step;
        for (Change& change : one.changes) {
            command.changes.push_back(std::move(change));
        }
    }
    command.setLabel(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Renumber %1"), ids.size()));
    return command;
}

Command placeMatrixLamps(const Game& game, const std::string& matrixId)
{
    const Component* matrix = game.find(matrixId);
    if (!matrix || matrix->kind != ComponentKind::LampMatrix) {
        return {};
    }
    Game scratch = game;
    std::vector<Command> commands;
    const auto add = [&](Command command) {
        applyChanges(scratch, command, false);
        commands.push_back(std::move(command));
    };
    // All the rows the machine has, so that every lamp finds its place.
    const std::optional<int> rows = model::lampMatrixRows(model::lampMatrixPlatform(game));
    if (rows && model::intField(matrix->fields, "rows") < *rows) {
        add(replaceWith(game, matrixId, {}, {}, [&](Component& component) {
            component.fields.set("rows", Value::integer(*rows));
        }));
    }
    for (const Component* lamp : game.childrenOf(matrixId, ComponentKind::MatrixLamp)) {
        const std::optional<int64_t> position = model::lampMatrixPosition(scratch, *lamp);
        if (!position) {
            continue;
        }
        add(replaceWith(game, lamp->id, {}, {}, [&](Component& component) {
            component.fields.set("port", Value::integer(*position));
        }));
    }
    return combine(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Place the lamps by their numbers")),
        std::move(commands));
}

bool canDuplicate(ComponentKind kind)
{
    return kind != ComponentKind::Game;
}

Command duplicateComponents(const Game& game, const std::vector<std::string>& ids,
                            std::vector<std::string>* newIds)
{
    // A copy pasted where the original is: what belongs to it comes along, and numbers and
    // places that are taken become free ones.
    Game scratch = game;
    Command command;
    for (const std::string& id : ids) {
        const Component* original = scratch.find(id);
        if (!original || !canDuplicate(original->kind)) {
            continue;
        }
        const std::string_view parentKey = model::kindInfo(original->kind).parentKey;
        const std::string parent =
            parentKey.empty() ? std::string() : model::textField(original->fields, parentKey);
        PasteResult pasted = pasteComponents(scratch, copyComponents(scratch, {id}), parent);
        if (!pasted.error.empty() || pasted.command.isEmpty()) {
            continue;
        }
        applyChanges(scratch, pasted.command, false);
        for (Change& change : pasted.command.changes) {
            command.changes.push_back(std::move(change));
        }
        if (newIds) {
            newIds->insert(newIds->end(), pasted.newIds.begin(), pasted.newIds.end());
        }
    }
    command.setLabel(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Duplicate %1"), ids.size()));
    return command;
}

Command setAsset(const Game& game, const std::string& path, std::optional<model::Asset> asset)
{
    Command command;
    std::optional<model::Asset> before;
    for (const model::Asset& existing : game.assets()) {
        if (existing.path == path) {
            before = existing;
        }
    }
    if (!before && !asset) {
        return command;
    }
    if (asset) {
        asset->path = path;
    }
    command.setLabel(text::message(!asset ? QT_TRANSLATE_NOOP("ppucconfig::core", "Remove %1")
                                       : before
                                       ? QT_TRANSLATE_NOOP("ppucconfig::core", "Replace %1")
                                       : QT_TRANSLATE_NOOP("ppucconfig::core", "Add %1"),
                                   path));
    command.assets.push_back({path, std::move(before), std::move(asset)});
    return command;
}

Command combine(text::Message label, std::vector<Command> commands)
{
    Command combined = combine(std::string(), std::move(commands));
    combined.setLabel(std::move(label));
    return combined;
}

Command combine(std::string label, std::vector<Command> commands)
{
    Command combined;
    combined.label = std::move(label);
    for (Command& command : commands) {
        for (Change& change : command.changes) {
            combined.changes.push_back(std::move(change));
        }
        for (AssetChange& change : command.assets) {
            combined.assets.push_back(std::move(change));
        }
    }
    return combined;
}

namespace {

bool isSegmentLed(const Component& led)
{
    return model::textField(led.fields, "ledRole") == "segment";
}

// An LED inserted into the scratch game and the command, with the fields given over those
// model::newFields() makes.
void insertLed(Game& scratch, Command& command, const std::string& stringId, const Value& fields)
{
    Command added = addComponent(scratch, ComponentKind::Led, stringId);
    if (added.changes.size() != 1) {
        return;
    }
    Component& led = added.changes.front().after;
    for (const Value::Member& member : fields.members()) {
        led.fields.set(member.first, member.second);
    }
    applyChanges(scratch, added, false);
    command.changes.push_back(std::move(added.changes.front()));
}

void append(Game& scratch, Command& command, Command more)
{
    applyChanges(scratch, more, false);
    for (Change& change : more.changes) {
        command.changes.push_back(std::move(change));
    }
}

} // namespace

Command addLedRun(const Game& game, const std::string& stringId, const LedRun& run,
                  std::string* error, text::Message* errorText)
{
    const auto fail = [&](text::Message message) {
        if (error) {
            *error = text::render(message);
        }
        if (errorText) {
            *errorText = std::move(message);
        }
    };
    Command command;
    const Component* string = game.find(stringId);
    if (!string || string->kind != ComponentKind::LedString || run.first < 0 ||
        run.last < run.first) {
        fail(text::message(QT_TRANSLATE_NOOP(
            "ppucconfig::core", "the run needs a string and a first LED not after the last")));
        return command;
    }
    std::vector<std::string> clashes;
    std::vector<std::string> segmentLeds;
    for (const Component* led : game.childrenOf(stringId, ComponentKind::Led)) {
        const int64_t position = model::intField(led->fields, "ledNumber", -1);
        if (position < run.first || position > run.last) {
            continue;
        }
        if (isSegmentLed(*led)) {
            segmentLeds.push_back(led->id);
        } else {
            clashes.push_back(std::to_string(position + 1) + " (" +
                              model::textField(led->fields, "description") + ")");
        }
    }
    if (!clashes.empty()) {
        std::string list;
        for (const std::string& clash : clashes) {
            list += (list.empty() ? "" : ", ") + clash;
        }
        fail(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "positions already taken: %1"),
                           list));
        return command;
    }
    Game scratch = game;
    for (const std::string& id : segmentLeds) {
        append(scratch, command, removeComponent(scratch, id));
    }
    for (int64_t position = run.first; position <= run.last; ++position) {
        Value fields = Value::map();
        // Named by the position counted from 1, as the tool shows it.
        fields.set("description", Value::string(run.name + " " + std::to_string(position + 1)));
        fields.set("number", Value::integer(run.number));
        fields.set("ledNumber", Value::integer(position));
        fields.set("ledRole", Value::string(run.role));
        fields.set("color", Value::string(run.color));
        insertLed(scratch, command, stringId, fields);
    }
    if (run.last >= model::intField(string->fields, "amount")) {
        append(scratch, command, setField(scratch, stringId, "amount", Value::integer(run.last + 1)));
    }
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add %1 LEDs"),
                                   run.last - run.first + 1));
    return command;
}

Command syncSegmentLeds(const Game& game, const std::string& stringId)
{
    Command command;
    const Component* string = game.find(stringId);
    if (!string || string->kind != ComponentKind::LedString) {
        return command;
    }
    // Which segment covers each position.
    std::map<int64_t, int64_t> covered;
    if (const Value* segments = string->fields.find("segments"); segments && segments->isList()) {
        for (const Value& segment : segments->items()) {
            const int64_t number = model::intField(segment, "number");
            const int64_t from = model::intField(segment, "from");
            const int64_t to = std::min<int64_t>(model::intField(segment, "to"), from + 2047);
            for (int64_t position = std::max<int64_t>(from, 0); position <= to; ++position) {
                covered.emplace(position, number);
            }
        }
    }
    std::set<int64_t> others;
    std::map<int64_t, std::vector<const Component*>> segmentLeds;
    for (const Component* led : game.childrenOf(stringId, ComponentKind::Led)) {
        const int64_t position = model::intField(led->fields, "ledNumber", -1);
        if (isSegmentLed(*led)) {
            segmentLeds[position].push_back(led);
        } else {
            others.insert(position);
        }
    }
    Game scratch = game;
    const std::string name = model::textField(string->fields, "description");
    const auto nameAt = [&](int64_t position, int64_t segment) {
        return name + " segment " + std::to_string(segment) + " LED " +
               std::to_string(position + 1);
    };
    // Gone: outside every segment, under another LED, or a second one at a position. One that
    // stays takes the name of the segment it is in now: segments drawn anew keep their LEDs,
    // which had the old segment's number, or the string's old name.
    for (const auto& [position, leds] : segmentLeds) {
        for (std::size_t i = 0; i < leds.size(); ++i) {
            const auto segment = covered.find(position);
            if (i > 0 || segment == covered.end() || others.count(position)) {
                append(scratch, command, removeComponent(scratch, leds[i]->id));
            } else if (const std::string expected = nameAt(position, segment->second);
                       model::textField(leds[i]->fields, "description") != expected) {
                append(scratch, command,
                       setField(scratch, leds[i]->id, "description", Value::string(expected)));
            }
        }
    }
    for (const auto& [position, segment] : covered) {
        if (others.count(position) || segmentLeds.count(position)) {
            continue;
        }
        Value fields = Value::map();
        fields.set("description", Value::string(nameAt(position, segment)));
        fields.set("number", Value::integer(0));
        fields.set("ledNumber", Value::integer(position));
        fields.set("ledRole", Value::string("segment"));
        fields.set("color", Value::string("000000"));
        insertLed(scratch, command, stringId, fields);
    }
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Segment LEDs")));
    return command;
}

void addSegmentLeds(Game& game)
{
    std::vector<std::string> strings;
    for (const Component* string : game.ofKind(ComponentKind::LedString)) {
        strings.push_back(string->id);
    }
    for (const std::string& id : strings) {
        const Command sync = syncSegmentLeds(game, id);
        applyChanges(game, sync, false);
    }
}

Command withSegmentLeds(const Game& game, Command command)
{
    // The strings whose segments or LEDs the command changes, before and after.
    std::set<std::string> strings;
    auto note = [&](const Component& component) {
        if (component.kind == ComponentKind::LedString) {
            strings.insert(component.id);
        } else if (component.kind == ComponentKind::Led) {
            strings.insert(model::textField(component.fields, "string"));
        }
    };
    for (const Change& change : command.changes) {
        if (change.type != Change::Type::Insert) {
            note(change.before);
        }
        if (change.type != Change::Type::Erase) {
            note(change.after);
        }
    }
    if (strings.empty()) {
        return command;
    }
    Game scratch = game;
    applyChanges(scratch, command, false);
    for (const std::string& id : strings) {
        Command sync = syncSegmentLeds(scratch, id);
        if (!sync.isEmpty()) {
            applyChanges(scratch, sync, false);
            for (Change& change : sync.changes) {
                command.changes.push_back(std::move(change));
            }
        }
    }
    return command;
}

Command withPolledBoards(const Game& game, Command command)
{
    bool touchesSwitches = false;
    std::set<std::string> boardsSetByCommand;
    for (const Change& change : command.changes) {
        for (const Component* component : {&change.before, &change.after}) {
            switch (component->kind) {
            case ComponentKind::Switch:
            case ComponentKind::SwitchMatrix:
            case ComponentKind::MatrixSwitch:
                touchesSwitches = true;
                break;
            default:
                break;
            }
        }
        if (change.type == Change::Type::Replace && change.after.kind == ComponentKind::Board) {
            const Value* before = change.before.fields.find("pollEvents");
            const Value* after = change.after.fields.find("pollEvents");
            const bool same = (!before && !after) ||
                              (before && after && before->isScalar() && after->isScalar() &&
                               before->text() == after->text());
            if (!same) {
                boardsSetByCommand.insert(change.after.id);
            }
        }
    }
    if (!touchesSwitches) {
        return command;
    }
    Game scratch = game;
    applyChanges(scratch, command, false);
    for (const Component* board : scratch.ofKind(ComponentKind::Board)) {
        if (boardsSetByCommand.count(board->id) || model::isVirtualBoard(*board) ||
            !model::boardRefusesPolling(*board) || !model::boardHasSwitches(scratch, *board)) {
            continue;
        }
        const Component* before = game.find(board->id);
        if (before && model::boardHasSwitches(game, *before)) {
            // It had switches and said false all the same: that was chosen.
            continue;
        }
        Command automatic = setField(scratch, board->id, "pollEvents", std::nullopt);
        applyChanges(scratch, automatic, false);
        for (Change& change : automatic.changes) {
            command.changes.push_back(std::move(change));
        }
    }
    return command;
}

Command shiftLedPositions(const Game& game, const std::vector<std::string>& ids, int64_t by,
                          std::string* error, text::Message* errorText)
{
    Command command;
    for (const std::string& id : ids) {
        const Component* led = game.find(id);
        if (!led || led->kind != ComponentKind::Led) {
            continue;
        }
        const int64_t position = model::intField(led->fields, "ledNumber") + by;
        if (position < 0) {
            text::Message message =
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 would be at %2"),
                              model::textField(led->fields, "description"), position + 1);
            if (error) {
                *error = text::render(message);
            }
            if (errorText) {
                *errorText = std::move(message);
            }
            return {};
        }
        Command one = setField(game, id, "ledNumber", Value::integer(position));
        for (Change& change : one.changes) {
            command.changes.push_back(std::move(change));
        }
    }
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Shift %1 LEDs"),
                                   command.changes.size()));
    return command;
}

Command reorder(const Game& game, const std::vector<std::string>& ids, int64_t first, int64_t step)
{
    Command command;
    int64_t weight = first;
    for (const std::string& id : ids) {
        Command one = setField(game, id, "weight", Value::integer(weight));
        weight += step;
        for (Change& change : one.changes) {
            command.changes.push_back(std::move(change));
        }
    }
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Reorder")));
    return command;
}

} // namespace ppucconfig::edit
