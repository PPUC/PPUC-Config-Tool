#pragma once

namespace ppucconfig::model {

// How much a setting matters to someone setting up a game, so that a form can show what a
// newcomer needs and leave the rest to `Show all settings`. A setting with a value is shown
// whatever its tier.
enum class Tier {
    // What a game does not run right without: the ROM, the engine, a device's board and port,
    // a coil's power and bound, the DMD.
    Important,
    // What changes how the game plays or looks, with a default that works.
    Optional,
    // What follows from what the project holds unless it is set (the packs' and the rules'
    // switches in ppuc.ini, runtime::derivedIniKeys): shown, set only to override.
    Automatic,
    // What only matters on unusual hardware or for tuning: paths the game folder implies,
    // timings, debouncing, firmware updates, rendering details.
    Expert,
    // Diagnostics for one run on the real machine (ppuc.ini's Debug*, BenchTest, No*,
    // SwitchMonitor): not part of a project. The Play dialog passes them as ppuc-pinmame's
    // options.
    RunTime,
};

} // namespace ppucconfig::model
