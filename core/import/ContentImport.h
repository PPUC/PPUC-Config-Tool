#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::dcd {

// Imports a game from config-tool's default_content_deploy export: a content folder with node/,
// media/ and file/ (as ppuc_games/<game>/content). docs/DESIGN.md, "Importers".
//
// A content folder can hold more than one game: config-tool's export leaked entities of earlier
// exports into later ones (t2 and tmwrp carry a copy of Flash). So a game is chosen, and the
// import follows the references from it: its boards, what is on them, its rules, DIP switches and
// ppuc settings. Every node keeps its UUID as the component's ID.
//
// What config-tool's exporter did is done the same way: pins become GPIOs, roles on devices
// become the switches and coils game.yaml names, the game's ppuc settings become ppuc.ini with
// the exporter's defaults, and the files it copied into a game folder become assets at the
// same paths. What has no place yet is reported, never dropped silently.

struct ContentGame {
    std::string uuid;
    std::string title;
};

struct ContentImportResult {
    std::optional<model::Game> game;
    // Why nothing was imported, or what was not carried over.
    std::vector<std::string> messages;
    // The same as messages, for the window to translate.
    std::vector<text::Message> messageTexts;

    void add(text::Message message) { text::add(messages, messageTexts, std::move(message)); }
};

// The games of a content folder; empty, with `error` (and `errorText`, the same as a message)
// set, when it cannot be read.
[[nodiscard]] std::vector<ContentGame> listContentGames(const std::filesystem::path& folder,
                                                        std::string* error = nullptr,
                                                        text::Message* errorText = nullptr);

// Imports the game of the UUID or title; with an empty `game`, the folder's only game.
[[nodiscard]] ContentImportResult importContent(const std::filesystem::path& folder,
                                                const std::string& game = {});

// Whether a folder looks like a content export (it has node/ with JSON files).
[[nodiscard]] bool isContentFolder(const std::filesystem::path& folder);

// The text of a Drupal formatted field ("<p>Williams Flash</p>") without its markup: paragraphs,
// line breaks and list items become lines, the other tags go, entities are decoded.
[[nodiscard]] std::string plainTextOfHtml(std::string_view html);

} // namespace ppucconfig::dcd
