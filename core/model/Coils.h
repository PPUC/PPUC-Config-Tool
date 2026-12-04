#pragma once

// What a coil is to the board, by its fields: io-boards' own rule
// (FastSwitchOutputHolds in its Event.h, libppuc's HoldsWhileSwitchClosed), so that the tool's
// checks and proposals judge an output as the board will drive it.

#include <cstdint>

#include "model/Game.h"
#include "value/Value.h"

namespace ppucconfig::model {

// The cool-down proposed for a sling or a jet: io-boards' fallback when there is none
// (FAST_SWITCH_REFIRE_LOCKOUT_MS). A kick rattles the leaf shut again; without a pause one hit
// would be a burst.
inline constexpr int64_t kProposedKickCoolDownMs = 100;

// A coil the board fires from a switch of its own (a flipper button, a sling's or a jet's leaf).
[[nodiscard]] inline bool hasFastFlipSwitch(const value::Value& fields)
{
    const value::Value* fastFlip = fields.find("fastFlipSwitch");
    return fastFlip && (fastFlip->isString() || fastFlip->toInteger().value_or(0) != 0);
}

// A coil that stays on for as long as its switch is closed: a flipper winding. An end-of-stroke
// switch, a hold power or no maximum pulse time makes it one.
[[nodiscard]] inline bool holdsWhileSwitchClosed(const value::Value& fields)
{
    if (textField(fields, "type") != "coil" || !hasFastFlipSwitch(fields)) {
        return false;
    }
    const value::Value* stops = fields.find("stopSwitches");
    const bool hasStops = stops && stops->isList() && !stops->items().empty();
    return intField(fields, "maxPulseTime") == 0 ||
           intField(fields, "holdPowerActivationTime") > 0 || hasStops;
}

// A sling or a jet: a coil its switch fires for a fixed kick, holding nothing.
[[nodiscard]] inline bool isKick(const value::Value& fields)
{
    return textField(fields, "type") == "coil" && hasFastFlipSwitch(fields) &&
           !holdsWhileSwitchClosed(fields);
}

} // namespace ppucconfig::model
