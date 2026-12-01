#pragma once

#include <string>
#include <vector>

#include "model/Game.h"
#include "value/Value.h"

namespace ppucconfig::runtime {

// The game folder ppuc-pinmame runs, generated from the project part (docs/DESIGN.md, "The
// project file"): what every save writes beside project/ and what an export for distribution
// consists of. Assets (model::Asset) are not generated; they are copied as they are.

// Names in the game folder.
inline constexpr const char* kIoBoardsFile = "io-boards.yaml";
inline constexpr const char* kGameFile = "game.yaml";
inline constexpr const char* kIniFile = "ppuc.ini";
inline constexpr const char* kRulesFolder = "rules";

// The keys of the game component (model::Game::game()).
inline constexpr const char* kGameTitle = "title";
// io-boards.yaml's top level as it was read, except for the sections made of components.
// Those keep their place as null members ("boards", "switches", "pwmOutput", "ledStripes").
inline constexpr const char* kGameIoBoards = "ioBoards";
// game.yaml as it was read: tilt, ballSave, emGame, kit.
inline constexpr const char* kGameGameYaml = "gameYaml";
// ppuc.ini, by section.
inline constexpr const char* kGameIni = "ini";

// The blocks that belong in game.yaml, not in io-boards.yaml; ppuc refuses one in both.
[[nodiscard]] bool isGameBlock(const std::string& key);

struct GeneratedFile {
    std::string path;
    std::string bytes;
};

struct RuntimePart {
    std::vector<GeneratedFile> files;
    // What could not be generated as the project says: a reference to a component that is
    // gone, a device on a board that is not there. The files are written regardless.
    std::vector<std::string> issues;
};

// io-boards.yaml as a document, for the generator and for comparing.
[[nodiscard]] value::Value ioBoardsDocument(const model::Game& game,
                                            std::vector<std::string>* issues = nullptr);

[[nodiscard]] RuntimePart generateRuntimePart(const model::Game& game);

// The file name of a rule in rules/: the one it was imported with, or "<weight>-<title>.lua" as
// config-tool names them (weight four digits, title in lower case with dashes).
[[nodiscard]] std::string ruleFileName(const model::Component& rule);

} // namespace ppucconfig::runtime
