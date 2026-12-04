#pragma once

#include <string_view>

namespace ppucconfig::model {

// How much a ppuc.ini key matters to someone setting up a game, so that the form can show what a
// newcomer needs and leave the rest to an expert view. Kept by hand beside the generated key
// table (IniKeys.cpp); a test fails while a key of the table has no tier.
enum class IniTier {
    // What a game does not run right without: the ROM, the engine, the packs it uses, the DMD.
    Important,
    // What changes how the game plays or looks, with a default that works.
    Optional,
    // What only matters on unusual hardware or for tuning: paths the game folder implies,
    // timings, firmware updates, rendering details.
    Expert,
    // Diagnostics for one run on the real machine (Debug*, BenchTest, No*, SwitchMonitor): not
    // part of a project. The Run dialog passes them as ppuc-pinmame's options.
    RunTime,
};

// The key's tier; Expert for a key the table does not know (one only an older or newer ppuc
// reads).
[[nodiscard]] IniTier iniTier(std::string_view section, std::string_view key);
// Whether the key's tier is in the table (the test of the table).
[[nodiscard]] bool hasIniTier(std::string_view section, std::string_view key);

} // namespace ppucconfig::model
