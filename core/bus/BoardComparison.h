#pragma once

#include <map>
#include <string>
#include <vector>

#include "bus/BusProtocol.h"
#include "model/Game.h"
#include "text/Message.h"
#include "validate/Validation.h"

namespace ppucconfig::bus {

// The boards found on the bus against the project's boards (docs/BOARDS.md, Compare).

enum class BoardState {
    // Configured and answering, with the configured type.
    Present,
    // Configured, on the bus, and silent.
    Missing,
    // Declared `virtual: true`: the host plays it, nothing on the bus answers for it.
    Virtual,
    // Declared virtual, and something answers at its address.
    VirtualAnswers,
    // Answers, and the project has no board with this address.
    NotConfigured,
    // Answers as another type than the project gives it.
    TypeDiffers,
};

struct BoardRow {
    int address = -1;
    // The board's component, empty for a board the project does not have.
    std::string componentId;
    std::string configuredType;
    BoardState state = BoardState::Missing;
    // What it reported, when it answered.
    BoardReport found;
};

struct Comparison {
    // One row per address that is configured or answers, in address order.
    std::vector<BoardRow> rows;
    // What to do about it: one issue per finding, about the board's component (the game for a
    // board the project lacks).
    std::vector<validate::Issue> issues;
};

// The project's boards and the scan. `shipped` is the newest firmware version ppuc ships per
// board type ("IO_16_8_1" -> "0.5.12"), from its firmware folder; a board running older
// firmware is reported, as is firmware too old for what the project's rules use (GI colour
// programs, lamp colours, switching a fast flip).
[[nodiscard]] Comparison compareBoards(const model::Game& game,
                                       const std::vector<BoardReport>& scan,
                                       const std::map<std::string, std::string>& shipped = {});

// A board type's name as the project writes it: empty means IO_16_8_1.
[[nodiscard]] std::string configuredBoardType(const model::Component& board);

} // namespace ppucconfig::bus
