#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "model/Game.h"
#include "sim/MachineState.h"

namespace ppucconfig::sim {

// A frame on the bus in words, with the project's names where it knows them (io-boards'
// PPUCProtocolV2.h for the layout, Event.h for the configuration's topics and keys):
//
// - a config frame or its acknowledgement: which board, which device (found from the tuple that
//   began its configuration, its GPIO or its number), which setting, the value with its unit;
// - an output frame: the coils and lamps on, by the numbers and names the mapping frames gave
//   their bits, and what changed since the host's frame before;
// - a switch frame: the switches closed and what changed since that board's frame before;
// - a mapping frame: which device a bit is.
struct FrameText {
    // One line, for a list.
    std::string summary;
    // The whole of it, a line each, for a panel.
    std::vector<std::string> lines;
};

// The frame at `index` of the state's frames, read against the frames before it. `game` may be
// null: then numbers stand for names.
[[nodiscard]] FrameText describeFrame(
    const MachineState& state, std::size_t index, const model::Game* game);

} // namespace ppucconfig::sim
