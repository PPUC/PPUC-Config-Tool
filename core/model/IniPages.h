#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "value/Value.h"

namespace ppucconfig::model {

// The page of the window each ppuc.ini key is edited on: pages by task, not by file. The
// machine's keys (runtime::isVariantIniKey false) are on "display", "sound", "attract" and
// "operation" (each display on a page of its own below "display": "display:ZeDMD",
// "display:Translite"), a variant's on "packs" and "menu". "" for [Game]: those keys are the variant's
// own fields (Engine, Rom, AltSoundHardware), on its main page. Every key is on the raw page
// "ini" too, which the window shows with `Show all settings`.
[[nodiscard]] std::string_view iniPage(std::string_view section, std::string_view key);

inline constexpr std::string_view kRawIniPage = "ini";

// The DMDs a machine can have, as ppuc.ini's sections (libdmdutil's and ppuc's virtual DMD), in
// the order they are offered.
[[nodiscard]] const std::vector<std::string_view>& dmdSections();
// The pages below Displays in the tree: the DMD the machine has (each enabled one when several
// are, every one with `all`), then the translite's screen. "display:<section>".
[[nodiscard]] std::vector<std::string> displayPages(const value::Value* ini, bool all);
// The DMD the ini enables: its section, "" when none is enabled (ppuc's defaults apply), "*"
// when several are.
[[nodiscard]] std::string chosenDmd(const value::Value* ini);
// The ini with only `section`'s DMD enabled, every other one disabled; with "" no DMD's
// `Enabled` set, so that ppuc's defaults apply.
[[nodiscard]] value::Value withDmd(const value::Value* ini, std::string_view section);

} // namespace ppucconfig::model
