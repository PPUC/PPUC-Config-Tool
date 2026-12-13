#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "io/Csv.h"
#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::runtime {

// What the pack editors (PupPack.h, AltSoundPack.h) share: a CSV file of a pack, read from the
// game's assets and written back only when it changed, the pack's other files, and what a check
// found.

struct PackCsv {
    // Its path in the game folder; the pack's folder and its name when it is new.
    std::string path;
    io::Csv csv;
    // The bytes as read; nothing when the pack has no such file yet.
    std::optional<std::string> original;
};

// The file `name` of the pack's folder, its name's case ignored as VPX does; a new, empty one
// with `header` when the folder has none.
[[nodiscard]] PackCsv readPackCsv(const std::vector<model::Asset>& assets,
                                  const std::string& folder, const std::string& name,
                                  const std::vector<std::string>& header);
// The file as an asset of bytes when it differs from what was read (or is new); nothing else.
[[nodiscard]] std::optional<model::Asset> changedPackCsv(const PackCsv& file);

// The pack's files below its folder, relative to it ("intro/intro.mp4"), sorted.
[[nodiscard]] std::vector<std::string> packFilesIn(const std::vector<model::Asset>& assets,
                                                   const std::string& folder);
// The same name with its case ignored, for VPX's case-insensitive lookups.
[[nodiscard]] bool sameNameIgnoringCase(const std::string& a, const std::string& b);

struct PackIssue {
    // An error: the plugin leaves the row out, or does not load the pack. Else a warning.
    bool error = false;
    // The line in the CSV's `lines` it is about; npos for the file as a whole.
    std::size_t line = static_cast<std::size_t>(-1);
    // Which file it is about ("triggers.pup").
    std::string file;
    text::Message text;
};

} // namespace ppucconfig::runtime
