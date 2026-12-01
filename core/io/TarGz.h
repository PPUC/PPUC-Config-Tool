#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ppucconfig::io {

// config-tool's downloads are gzip-compressed tar archives (PHP's PharData): the game folder
// archive (PPUC_Game_Folder_<game>_<uuid>.tar.gz, "<name>/ppuc/io-boards.yaml") and the content
// archive (<Game>_<uuid>.tar.gz, "content/node/...").

// Whether the file name says .tar.gz or .tgz.
[[nodiscard]] bool isTarGz(const std::filesystem::path& path);

struct TarGzResult {
    bool ok = false;
    std::string error;
    // Entries that were not unpacked: names leaving the target, links, devices.
    std::vector<std::string> skipped;
};

// Unpacks the archive into `target` (created when missing), streaming: nothing is held in
// memory beyond a buffer, as a game folder with a PUP pack runs to gigabytes. Entry names are
// data; one that would leave `target` is skipped (zipEntryIsSafe()).
[[nodiscard]] TarGzResult extractTarGz(const std::filesystem::path& archive,
                                       const std::filesystem::path& target);

} // namespace ppucconfig::io
