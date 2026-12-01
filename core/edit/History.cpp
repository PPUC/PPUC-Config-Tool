#include "edit/History.h"

#include <algorithm>
#include <set>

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
Command replaceWith(const Game& game, const std::string& id, std::string label,
                    std::string mergeKey, Edit edit)
{
    Command command;
    command.label = std::move(label);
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
    return replaceWith(game, id, "Change " + key, id + "/" + key, [&](Component& component) {
        model::setFieldAt(component.fields, key, std::move(value));
    });
}

Command setAttachment(const Game& game, const std::string& id, const std::string& name,
                      const std::string& text)
{
    return replaceWith(game, id, "Edit " + name, id + "/" + name, [&](Component& component) {
        component.attachments[name] = text;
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
    command.label = "Add " + std::string(model::kindName(kind));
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
    command.label = "Delete " + std::string(model::kindName(target->kind));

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
    for (std::size_t i = 0; i < game.components().size(); ++i) {
        const Component& component = game.components()[i];
        if (removed.count(component.id)) {
            continue;
        }
        Component after = component;
        if (cleaned(after)) {
            command.changes.push_back({Change::Type::Replace, i, component, std::move(after)});
        }
    }
    // game.yaml's lists of switches lose the removed ones too, as do the switch groups; a name
    // for a removed device goes.
    Component game_after = game.game();
    bool gameChanged = false;
    for (const runtime::GameBlockReference& reference : runtime::gameBlockReferences()) {
        Value* root = game_after.fields.find(reference.root);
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
    if (gameChanged) {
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
    command.label = command.changes.size() == 1
                        ? "Change " + key
                        : "Change " + key + " of " + std::to_string(command.changes.size());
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
        });
        number += step;
        for (Change& change : one.changes) {
            command.changes.push_back(std::move(change));
        }
    }
    command.label = "Renumber " + std::to_string(ids.size());
    return command;
}

bool canDuplicate(ComponentKind kind)
{
    switch (kind) {
    case ComponentKind::Switch:
    case ComponentKind::Output:
    case ComponentKind::PwmEffect:
    case ComponentKind::Led:
    case ComponentKind::LedEffect:
    case ComponentKind::MatrixSwitch:
    case ComponentKind::MatrixLamp:
    case ComponentKind::DipSwitch:
    case ComponentKind::Rule:
        return true;
    default:
        return false;
    }
}

Command duplicateComponents(const Game& game, const std::vector<std::string>& ids,
                            std::vector<std::string>* newIds)
{
    Command command;
    // Each copy is made from the game with the copies before it, so that they take different
    // numbers and connectors.
    Game scratch = game;
    for (const std::string& id : ids) {
        const Component* original = scratch.find(id);
        if (!original || !canDuplicate(original->kind)) {
            continue;
        }
        const Component copyOf = *original;
        const std::string_view parentKey = model::kindInfo(copyOf.kind).parentKey;
        const std::string parentId =
            parentKey.empty() ? std::string() : model::textField(copyOf.fields, parentKey);
        std::string newId;
        Command added = addComponent(scratch, copyOf.kind, parentId, &newId);
        if (added.changes.size() != 1) {
            continue;
        }
        Component& copy = added.changes.front().after;
        const Value fresh = copy.fields;
        copy.fields = copyOf.fields;
        copy.attachments = copyOf.attachments;
        // What has to differ: the number, the connector, a rule's place and file.
        for (const char* key : {"number", "port", "ledNumber", "weight"}) {
            if (const Value* value = fresh.find(key); value && copy.fields.find(key)) {
                copy.fields.set(key, *value);
            }
        }
        if (copy.kind == ComponentKind::Rule) {
            copy.fields.remove("file");
            const std::string title = model::textField(copy.fields, "title");
            copy.fields.set("title", Value::string(title + " (copy)"));
        }
        applyChanges(scratch, added, false);
        command.changes.push_back(std::move(added.changes.front()));
        if (newIds) {
            newIds->push_back(newId);
        }
    }
    command.label = "Duplicate " + std::to_string(command.changes.size());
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
    command.label = (!asset ? "Remove " : before ? "Replace " : "Add ") + path;
    command.assets.push_back({path, std::move(before), std::move(asset)});
    return command;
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

} // namespace ppucconfig::edit
