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

// The heading a key is under on a page by task: its section, but where the section is only the
// file's place for it, the section it belongs with ([Paths] MusicGapMs with [Audio]). The raw page
// keeps the file's sections.
[[nodiscard]] std::string_view iniGroup(std::string_view section, std::string_view key);

// A path setting the PPUC package's layout implies (a table folder with the game in
// ppuc/<game>/: io-boards.yaml, pinmame/, rules/, music/, translite-on.*, pup/): [Paths]
// ConfigFile, Rom, Serial, PinmamePath, Rules, MusicFiles, Translite, TransliteAttract and
// [Runtime] AltSoundFolder, PUPFolder. Older layouts are not supported: the tool never offers or
// writes them (runtime::dropObsoleteIniKeys).
[[nodiscard]] bool isObsoleteIniKey(std::string_view section, std::string_view key);

// The DMDs a machine can have, as ppuc.ini's sections (libdmdutil's and ppuc's virtual DMD), in
// the order they are offered.
[[nodiscard]] const std::vector<std::string_view>& dmdSections();
// The pages below the machine's Displays in the tree: every DMD that can be attached, a machine
// may have several, then the backbox screen ([Translite]). "display:<section>". The virtual DMD
// is a variant's ("display" of the variant): whether a game shows it on the backbox screen.
[[nodiscard]] std::vector<std::string> displayPages();
// Whether a DMD is active: its [<section>] Enabled, or, not set, ppuc's default (its reference's
// example: ZeDMD on USB is, the others are not).
[[nodiscard]] bool dmdActive(const value::Value* ini, std::string_view section);
// Its Enabled as written for `active`: 1 and 0 for libdmdutil's sections, true and false for the
// virtual DMD.
[[nodiscard]] std::string dmdEnabledText(std::string_view section, bool active);

} // namespace ppucconfig::model
