#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/PackFiles.h"

namespace ppucconfig::runtime {

// An AltSound pack's altsound.csv, as libaltsound reads it (altsound_csv_parser.cpp), for the
// pack editor: a row per sound command (ID, hex) with the sample it plays. Several rows of one
// ID are one sound of several samples, one of them played at random.
//
// The first eight columns are read by position (ID, CHANNEL, DUCK, GAIN, LOOP, STOP, NAME,
// FNAME); the columns PPUC's libaltsound adds after them (GROUP, STOPS, LOOP_START, LOOP_END,
// DUCKS, DUCK_ATTACK, DUCK_HOLD, DUCK_RELEASE) by their name in the header. libaltsound takes
// every '"' out of a line and splits it at every comma, so no field may hold either.
//
// Only this format: no PPUC game uses G-Sound's g-sound.csv or the legacy folder format, and the
// editor does not open those. altsound.ini, loops.json and the samples stay as they are.

inline constexpr const char* kAltSoundCsvFile = "altsound.csv";

// The columns the editor knows, in the order a new pack has them; the first eight are the
// classic ones.
[[nodiscard]] const std::vector<std::string_view>& altSoundColumns();
inline constexpr std::size_t kAltSoundClassicColumns = 8;

struct AltSoundPack {
    // "pinmame/altsound/<rom>/".
    std::string folder;
    PackCsv csv;
    // Why the editor does not open the pack ("it is a G-Sound pack"); empty when it does.
    text::Message unsupported;
    // The pack's files, relative to its folder.
    std::vector<std::string> files;
};

[[nodiscard]] AltSoundPack readAltSoundPack(const std::vector<model::Asset>& assets,
                                            const std::string& folder);
// A new pack: altsound.csv with the classic header (libaltsound writes altsound.ini itself).
[[nodiscard]] AltSoundPack newAltSoundPack(const std::string& folder);
[[nodiscard]] std::vector<model::Asset> changedAltSoundFiles(const AltSoundPack& pack);

// The column of that name (altSoundColumns()); with `add`, added to the header when the file
// has none. -1 when there is none.
int altSoundColumn(AltSoundPack& pack, std::string_view name, bool add);
[[nodiscard]] int altSoundColumn(const AltSoundPack& pack, std::string_view name);

// The ID as the packs write it ("0x1A2B"), and read; nothing for no hex number.
[[nodiscard]] std::string altSoundId(unsigned long id);
[[nodiscard]] std::optional<unsigned long> parseAltSoundId(std::string_view text);
// The first ID from 0x1000 up after every ID the pack has there: the commands of a game's own
// sounds, which a ROM does not send.
[[nodiscard]] unsigned long nextAltSoundId(const AltSoundPack& pack);

// A new row after the last one: a sound effect (CHANNEL -1) at full gain, not ducking; its line.
std::size_t addAltSoundRow(AltSoundPack& pack, unsigned long id, const std::string& name,
                           const std::string& file);

// What a field may hold: no '"' and no comma (a comma becomes a blank).
[[nodiscard]] std::string altSoundFieldText(std::string_view text);

[[nodiscard]] std::vector<PackIssue> checkAltSoundPack(const AltSoundPack& pack);

} // namespace ppucconfig::runtime
