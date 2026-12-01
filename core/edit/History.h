#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/Game.h"
#include "value/Value.h"

namespace ppucconfig::edit {

// Edits of a game as commands that can be undone, kept in the core as ColorizingDMD keeps its
// (core/edit/), so that the window, scripts and tests make the same edits the same way.
//
// A command is a list of changes to components, each holding the component before and after.
// Undo applies them backwards. The commands are made by the functions below from the game as it
// is; they do not change it themselves.

struct Change {
    enum class Type {
        // The component at `index` (kGameIndex: the game itself) goes from `before` to `after`.
        Replace,
        // `after` is inserted at `index`.
        Insert,
        // `before`, at `index`, is removed.
        Erase,
    };
    Type type = Type::Replace;
    std::size_t index = 0;
    model::Component before;
    model::Component after;
};

inline constexpr std::size_t kGameIndex = static_cast<std::size_t>(-1);

struct Command {
    // What it does, for the Undo and Redo menu entries ("Change maxPulseTime").
    std::string label;
    std::vector<Change> changes;
    // Commands with the same key that follow each other are one step: typing a number into a
    // field is one edit, not one per digit. Empty: never merged.
    std::string mergeKey;

    [[nodiscard]] bool isEmpty() const { return changes.empty(); }
};

class History {
public:
    // Applies the command to the game and makes it the one to undo. An empty command changes
    // nothing and is not kept.
    void apply(model::Game& game, Command command);
    void undo(model::Game& game);
    void redo(model::Game& game);

    [[nodiscard]] bool canUndo() const { return !m_done.empty(); }
    [[nodiscard]] bool canRedo() const { return !m_undone.empty(); }
    [[nodiscard]] std::string undoLabel() const;
    [[nodiscard]] std::string redoLabel() const;

    // The game as it is now is the one saved; isModified() is false until it changes again,
    // also when the changes after it are undone.
    void markSaved();
    [[nodiscard]] bool isModified() const;
    // Forgets every command, for a game that was opened or created.
    void clear(bool modified = false);

private:
    std::vector<Command> m_done;
    std::vector<Command> m_undone;
    // How many commands were done when the game was saved; nothing when that state cannot be
    // reached by undo and redo any more.
    std::optional<std::size_t> m_savedAt = 0;
};

// Applies the changes of a command in order, or undoes them in reverse order.
void applyChanges(model::Game& game, const Command& command, bool undo);

// A field of a component, at a dotted path for the game's settings; nothing removes it.
[[nodiscard]] Command setField(const model::Game& game, const std::string& id,
                               std::string_view path, std::optional<value::Value> value);
// An attachment of a component (a rule's Lua).
[[nodiscard]] Command setAttachment(const model::Game& game, const std::string& id,
                                    const std::string& name, const std::string& text);
// A new component of the kind with the fields model::newFields() gives it, after the last of its
// kind. `newId` receives its ID.
[[nodiscard]] Command addComponent(const model::Game& game, model::ComponentKind kind,
                                   const std::string& parentId, std::string* newId = nullptr);
// The component, everything that belongs to it (a board's devices, a string's LEDs), and the
// references to them in other components' lists. A single reference elsewhere (an output's
// fast-flip switch) becomes none; one in game.yaml stays, and is reported as naming nothing.
[[nodiscard]] Command removeComponent(const model::Game& game, const std::string& id);

} // namespace ppucconfig::edit
