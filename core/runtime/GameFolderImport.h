#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"

namespace ppucconfig::runtime {

// Reads a runtime game folder into a project (docs/DESIGN.md, "Importers"): io-boards.yaml, and
// game.yaml, ppuc.ini and rules/*.lua when they are there. Every other file becomes an asset,
// except what a machine writes while it runs (state/, PinMAME's nvram, cfg, snap and sta).
//
// Every device gets a new UUID, and references are made from numbers: an output's
// fastFlipSwitch and stopSwitches name the switch's ID when the switch is configured, and keep
// the number when it is not. game.yaml's blocks written into io-boards.yaml, as older folders do
// (emdemo), go to game.yaml.

struct ImportResult {
    std::optional<model::Game> game;
    // Why nothing was imported (game is empty), or what was imported differently than read.
    std::vector<std::string> messages;
};

// A source of the folder's files: a folder on disk, or the entries of a zip below a prefix.
struct FolderSource {
    // The file names, with forward slashes, relative to the game folder.
    std::vector<std::string> files;
    std::function<std::optional<std::string>(const std::string&)> read;
    // How a file that becomes an asset is reached.
    std::function<model::Asset(const std::string&)> asset;
};

[[nodiscard]] ImportResult importGameFolder(const FolderSource& source);
[[nodiscard]] ImportResult importGameFolder(const std::filesystem::path& folder);
// A zipped game folder: the game folder is where its io-boards.yaml is, at the top or in a
// folder of the zip (config-tool's archive holds "<name>/ppuc/io-boards.yaml").
[[nodiscard]] ImportResult importZippedGameFolder(const std::filesystem::path& zip);

// Whether a file of a game folder is a machine's, not the game's.
[[nodiscard]] bool isMachineState(const std::string& path);

} // namespace ppucconfig::runtime
