#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"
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

// A file of the runtime part the tool does not generate (model::Asset): added, replaced or
// removed at its path.
struct AssetChange {
    std::string path;
    std::optional<model::Asset> before;
    std::optional<model::Asset> after;
};

struct Command {
    // What it does, for the Undo and Redo menu entries ("Change maxPulseTime"), in English.
    std::string label;
    // The same as a message, for the window to translate; empty where the label was made
    // already translated (the window's own combine()s).
    text::Message labelText;
    std::vector<Change> changes;
    // Applied after the changes of components.
    std::vector<AssetChange> assets;
    // Commands with the same key that follow each other are one step: typing a number into a
    // field is one edit, not one per digit. Empty: never merged.
    std::string mergeKey;

    [[nodiscard]] bool isEmpty() const { return changes.empty() && assets.empty(); }
    // Sets the label and its English rendering.
    void setLabel(text::Message text);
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
    // The commands' labels as messages; empty patterns where they have none (see labelText).
    [[nodiscard]] text::Message undoLabelText() const;
    [[nodiscard]] text::Message redoLabelText() const;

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
// Several fields of one component in one step: what one setField() each, combined, cannot do,
// since a component's change is the whole of it.
[[nodiscard]] Command setFields(const model::Game& game, const std::string& id,
                                const std::vector<std::pair<std::string, std::optional<value::Value>>>& values);
[[nodiscard]] Command setAttachment(const model::Game& game, const std::string& id,
                                    const std::string& name, const std::string& text);
// Attachments of a component in one step (a rule's blocks and the Lua made from them); steps
// with the same merge key that follow each other are one.
[[nodiscard]] Command setAttachments(const model::Game& game, const std::string& id,
                                     const std::vector<std::pair<std::string, std::string>>& texts,
                                     text::Message label, std::string mergeKey = {});
// A rule built with blocks from now on (editorMode "blockly"): with no blocks yet, an empty
// workspace ("blockly.json" is "{}"); its Lua is made from them at their next change.
[[nodiscard]] Command useBlocks(const model::Game& game, const std::string& id);
// A new component of the kind with the fields model::newFields() gives it, after the last of its
// kind. `newId` receives its ID.
[[nodiscard]] Command addComponent(const model::Game& game, model::ComponentKind kind,
                                   const std::string& parentId, std::string* newId = nullptr);
// The component, everything that belongs to it (a board's devices, a string's LEDs), and the
// references to them in other components' lists. A single reference elsewhere (an output's
// fast-flip switch) becomes none; one in game.yaml stays, and is reported as naming nothing.
[[nodiscard]] Command removeComponent(const model::Game& game, const std::string& id);

// One field set to the same value in several components, as one step ("Change debounce of 12").
[[nodiscard]] Command setFieldOfAll(const model::Game& game, const std::vector<std::string>& ids,
                                    std::string_view path, std::optional<value::Value> value);
// The components numbered from `first` on in steps of `step`, in the order given.
[[nodiscard]] Command renumber(const model::Game& game, const std::vector<std::string>& ids,
                               int64_t first, int64_t step = 1);
// The lamps of a lamp matrix where their numbers say on the machine's platform, with the rows its
// matrix has (model/LampMatrix.h). Empty when nothing changes or the platform is not known.
[[nodiscard]] Command placeMatrixLamps(const model::Game& game, const std::string& matrixId);
// Copies of the components with what belongs to them (a board's devices, an output's effects),
// where the originals are, with the next free numbers and, on a board, the next free
// connectors (edit/Clipboard.h). `newIds` receives the copies' IDs in the order given.
[[nodiscard]] Command duplicateComponents(const model::Game& game,
                                          const std::vector<std::string>& ids,
                                          std::vector<std::string>* newIds = nullptr);
// Whether duplicateComponents() copies components of the kind.
[[nodiscard]] bool canDuplicate(model::ComponentKind kind);
// A file of the runtime part: added or replaced with `asset` (its path is `path`), or removed.
[[nodiscard]] Command setAsset(const model::Game& game, const std::string& path,
                               std::optional<model::Asset> asset);
// A run of LEDs on a string in one go, as config-tool's GiStringForm: positions first to last
// (inclusive, from 0 as io-boards.yaml has them), each named "<name> <position counted from 1>", with the lamp number (the GI string's number),
// color and role. Nothing when a position is taken by an LED that is not a segment LED (`error`
// says which); the string grows when the run goes beyond it.
struct LedRun {
    int64_t first = 0;
    int64_t last = 0;
    int64_t number = 0;
    std::string color = "FFFFFF";
    std::string name = "GI";
    std::string role = "gi";
};
[[nodiscard]] Command addLedRun(const model::Game& game, const std::string& stringId,
                                const LedRun& run, std::string* error = nullptr,
                                text::Message* errorText = nullptr);
// The segment LEDs of a string as its segments say, as config-tool's SegmentLeds hook: one LED
// with the role "segment" at every position a segment covers and no other LED has, and none
// elsewhere. What is set on one (its kind) stays while its position does.
[[nodiscard]] Command syncSegmentLeds(const model::Game& game, const std::string& stringId);
// Every string's segment LEDs brought in line, for an importer.
void addSegmentLeds(model::Game& game);
// The command with the segment LEDs of the strings it changes brought in line, as one step.
[[nodiscard]] Command withSegmentLeds(const model::Game& game, Command command);
// The command with "Polled for switches" back on Automatic for each board that gets its first
// active switch from it while it says false: false on a board without switches is what Automatic
// is there too, and was most likely never chosen (an imported io-boards.yaml writes it). A board
// whose pollEvents the command sets itself keeps what it sets; a virtual board is never polled.
[[nodiscard]] Command withPolledBoards(const model::Game& game, Command command);
// The LEDs' positions on their string moved by `by`; nothing when one would go below 0.
[[nodiscard]] Command shiftLedPositions(const model::Game& game,
                                        const std::vector<std::string>& ids, int64_t by,
                                        std::string* error = nullptr,
                                        text::Message* errorText = nullptr);
// The components (rules, slides) in this order: their weights first, first + step, ...
[[nodiscard]] Command reorder(const model::Game& game, const std::vector<std::string>& ids,
                              int64_t first = 100, int64_t step = 100);
// The commands as one step. Each must have been made from the game as the ones before it leave
// it, and no two may change the same component.
[[nodiscard]] Command combine(std::string label, std::vector<Command> commands);
[[nodiscard]] Command combine(text::Message label, std::vector<Command> commands);

} // namespace ppucconfig::edit
