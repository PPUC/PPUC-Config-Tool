#pragma once

#include <string>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::validate {

// What is wrong with a game, said where it can still be fixed: config-tool's form checks
// (BoardCapacity, CoilProtection, the matrix checks) and the ones libppuc and the firmware make
// when the machine starts. libppuc-check stays the last word on the generated files; these name
// the component and the field.

enum class Severity {
    // libppuc refuses the game, or the machine would misbehave (a coil nothing stops).
    Error,
    // Works, but probably not as meant.
    Warning,
};

struct Issue {
    Severity severity = Severity::Error;
    // The component it is about; empty for the game as a whole.
    std::string componentId;
    // The field to look at, or empty.
    std::string field;
    // In English (text rendered).
    std::string message;
    // For a rule's Lua (field "lua"): the 1-based line, or 0.
    int line = 0;
    // The message, for the window to translate.
    text::Message text;
};

// Every check, for the components that take part (disabled ones are not judged), and what the
// generator reports (a reference to something that is gone).
[[nodiscard]] std::vector<Issue> validate(const model::Game& game);

// The flipper power winding's limit: WPC's 30 to 40 ms (config-tool's DeviceDefaults).
inline constexpr int64_t kFlipperPowerMaxPulseMs = 40;
// A flipper with hold power whose maximum pulse time is shorter than this drops while a player
// still holds the button; a longer one is taken for a bound somebody wants.
inline constexpr int64_t kShortestFlipperHoldMs = 1000;

} // namespace ppucconfig::validate
