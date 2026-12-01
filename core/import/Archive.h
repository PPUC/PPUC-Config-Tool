#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "text/Message.h"

namespace ppucconfig::archive {

// config-tool's downloads as .tar.gz (io/TarGz.h), unpacked and told apart: the game folder
// archive holds "<name>/ppuc/io-boards.yaml", the content archive "content/node/...".

enum class Holds {
    Nothing,
    // A game folder: import it with runtime::importGameFolder().
    GameFolder,
    // A default_content_deploy export: import it with dcd::importContent().
    Content,
};

struct Unpacked {
    Holds holds = Holds::Nothing;
    // The game folder or the content folder, inside the target.
    std::filesystem::path folder;
    // Why nothing was found, or the entries left out.
    std::vector<std::string> messages;
    // The same as messages, for the window to translate.
    std::vector<text::Message> messageTexts;
};

// Unpacks the archive into `target` and finds the game folder (the shallowest io-boards.yaml)
// or the content folder (node/ with JSON) in it. The target must outlive the imported game:
// a game folder's assets are read from it when the project is saved.
[[nodiscard]] Unpacked unpack(const std::filesystem::path& archive,
                              const std::filesystem::path& target);

// A fresh folder for unpacking, below the system's temporary folder.
[[nodiscard]] std::filesystem::path newUnpackFolder();

} // namespace ppucconfig::archive
