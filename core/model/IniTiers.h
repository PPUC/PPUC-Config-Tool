#pragma once

#include <string_view>

#include "model/Tier.h"

namespace ppucconfig::model {

// The tier (model/Tier.h) of each ppuc.ini key, kept by hand beside the generated key table
// (IniKeys.cpp); a test fails while a key of the table has none.
using IniTier = Tier;

// The key's tier; Expert for a key the table does not know (one only an older or newer ppuc
// reads).
[[nodiscard]] IniTier iniTier(std::string_view section, std::string_view key);
// Whether the key's tier is in the table (the test of the table).
[[nodiscard]] bool hasIniTier(std::string_view section, std::string_view key);

} // namespace ppucconfig::model
