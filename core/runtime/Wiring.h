#pragma once

#include <string>

#include "model/Game.h"

namespace ppucconfig::runtime {

// The machine's wiring as a Markdown document someone can build it from (wiring.md), as
// config-tool's WiringDocument wrote it: per board, what is on which connector, the matrices'
// lines, the LED strings, the free connectors, and the cable colors entered on the devices.
//
// It is written from io-boards.yaml as the generator makes it (ioBoardsDocument()), so it can
// never describe a device the boards are not configured for, or leave out one they are.
// Devices are given by connector, the number printed on the board, not by the GPIO behind it.
[[nodiscard]] std::string wiringDocument(const model::Game& game);

inline constexpr const char* kWiringFile = "wiring.md";

} // namespace ppucconfig::runtime
