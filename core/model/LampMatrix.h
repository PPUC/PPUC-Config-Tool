// Where a lamp of the original matrix is on the board that runs it (Out_8x10): 8 switched supply
// columns by up to 10 ground rows, counted position = column x rows + row, from 0. A lamp's number
// says its column and row, but not every manufacturer counts along the columns.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "model/Game.h"

namespace ppucconfig::model {

// The rows of a platform's lamp matrix; nothing for a platform whose matrix the tool does not
// know (Gottlieb, Capcom ...).
[[nodiscard]] std::optional<int> lampMatrixRows(std::string_view platform);

// Which end of the board the machine's first column is at, a matrix's field `columns`: "hi1" (the
// columns run from Hi_1 to Hi_8) or "hi8" (from Hi_8 to Hi_1). The board's sockets for the
// original connectors of a Stern SAM and a WPC have the first column on Hi_8.
[[nodiscard]] std::string_view lampMatrixColumns(std::string_view platform);
// The matrix's own choice, or its platform's.
[[nodiscard]] std::string lampMatrixColumns(const Game& game, const Component& matrix);

// The position of the lamp with the number, as the machine was wired; nothing when the platform
// has no such lamp or its row is beyond `rows`.
[[nodiscard]] std::optional<int64_t> lampMatrixPosition(std::string_view platform, int64_t number,
                                                        int rows, std::string_view columns);

// The platform of the game's boards (ioBoards.platform), or empty.
[[nodiscard]] std::string lampMatrixPlatform(const Game& game);

// The same for a matrix lamp of the game. Only where a board runs the matrix: nothing while it is
// on none, or on one that cannot.
[[nodiscard]] std::optional<int64_t> lampMatrixPosition(const Game& game, const Component& lamp);

// How many of the matrix's enabled lamps are somewhere else than their number says.
[[nodiscard]] int misplacedLamps(const Game& game, const Component& matrix);

// After the number of a matrix lamp or the rows or columns of its matrix changed: `after` gets
// the position its number says in `now`, unless the author had put `before` somewhere else in
// `game`.
void followLampNumber(const Game& game, const Component& before, const Game& now,
                      Component& after);

} // namespace ppucconfig::model
