#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::runtime {

// Reads a runtime game folder into a project (docs/DESIGN.md, "Importers"): io-boards.yaml, and
// game.yaml, ppuc.ini and rules/*.lua when they are there. Every other file becomes an asset,
// except what a machine writes while it runs (state/, PinMAME's nvram, cfg, snap and sta).
//
// Every board, device, LED, effect and matrix gets a component with a new UUID, and references
// are made from numbers: an output's fastFlipSwitch and stopSwitches, and the switches and coils
// game.yaml names (gameBlockReferences()), become the device's ID where the project has it and
// stay numbers where it does not. game.yaml's blocks written into io-boards.yaml, as older
// folders do (emdemo), go to game.yaml.

struct ImportResult {
    std::optional<model::Game> game;
    // Why nothing was imported (game is empty), or what was imported differently than read.
    std::vector<std::string> messages;
    // The same as messages, for the window to translate.
    std::vector<text::Message> messageTexts;

    void add(text::Message message) { text::add(messages, messageTexts, std::move(message)); }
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
