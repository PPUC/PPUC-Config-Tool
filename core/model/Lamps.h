// The lamps of a game: which numbers an LED, a matrix lamp or an output follows. An LED may mix
// its color from three lamps, as a ROM drives an RGB insert (red, green and blue in place of
// number and color; io-boards 0.5.16, ppuc docs/PLATFORMS.md).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "model/Game.h"
#include "value/Value.h"

namespace ppucconfig::model {

// The lamps one game may use, whatever their numbers: the output frame's lamp bits.
inline constexpr std::size_t kMaxLamps = 256;

// The keys of the three lamps, in the order red, green, blue.
[[nodiscard]] const std::vector<std::string_view>& mixedLampKeys();

// Whether an LED (its fields, or its entry in io-boards.yaml) names a lamp for a channel. Its
// number and color do not apply then and are not written.
[[nodiscard]] bool mixesLamps(const value::Value& led);

// Whether such an LED takes its color from the levels of its lamps (`mixColors`), not from their
// on and off. To its board it is then one lamp, whose color libppuc sends.
[[nodiscard]] bool mixesColors(const value::Value& led);

// The lamp number an LED goes by where there is room for one: the first of the three it mixes,
// else its number; `fallback` without one.
[[nodiscard]] int64_t firstLamp(const value::Value& led, int64_t fallback = 0);

// The number as text: "101", or "101/102/103" for an LED that mixes three lamps.
[[nodiscard]] std::string lampText(const value::Value& led);

// The lamp numbers a component follows: an LED in the role of a lamp, a lamp of the matrix, an
// output of the type lamp. Empty for everything else.
[[nodiscard]] std::vector<int64_t> lampsOf(const Component& component);

// The GI strings of a machine, 1 to 5 as ppuc counts them.
inline constexpr int64_t kGiStrings = 5;

// Whether an output follows a GI string (type `gi`): bulbs or a strip on an ordinary output. Its
// number is the string's, never a coil's or a lamp's.
[[nodiscard]] bool isGiOutput(const Component& component);

} // namespace ppucconfig::model
