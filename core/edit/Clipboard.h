#pragma once

#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"

namespace ppucconfig::edit {

// Parts of a game as text, for the clipboard: copied in one game and pasted into the same or
// another. A part is copied with everything that belongs to it, as deleting it would take it
// along: a board with its switches, outputs (and their effects), LED strings (and their LEDs and
// effects) and matrices; an output with its effects.

// The components and what belongs to them, as JSON with the format "ppuc-config-components".
[[nodiscard]] std::string copyComponents(const model::Game& game,
                                         const std::vector<std::string>& ids);
// Whether text is such a copy.
[[nodiscard]] bool isCopiedComponents(const std::string& text);

struct PasteResult {
    Command command;
    // The pasted parts the copy named (not what came along with them), in its order.
    std::vector<std::string> newIds;
    // What was changed on the way: a reference to something the game does not have dropped, a
    // slide's picture the game lacks.
    std::vector<std::string> notes;
    // Why nothing is pasted; empty when it is.
    std::string error;
    // The notes and the error as messages, for the window to translate.
    std::vector<text::Message> noteTexts;
    text::Message errorText;
};

// Pastes a copy into the game, with new IDs: a part that belongs to something (a switch to a
// board) goes onto `targetId` when that is of the right kind or belongs to one (a switch chosen:
// its board), else onto what it belonged to when this game has it. A number another part of its
// kind has, a connector of the board another device uses, a position of the string another LED
// has, become the next free one. References among the copied parts follow them; one to a part
// outside the copy stays where this game has that part and is dropped where it has not.
[[nodiscard]] PasteResult pasteComponents(const model::Game& game, const std::string& text,
                                          const std::string& targetId);

} // namespace ppucconfig::edit
