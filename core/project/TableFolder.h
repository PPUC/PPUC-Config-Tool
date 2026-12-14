#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "project/ProjectFile.h"

namespace ppucconfig::project {

// A variant's table folder: Visual Pinball X's folder per table, which holds everything the
// table plays with, and which ppuc-pinmame runs as it is. config-tool-qt writes one per variant
// and zips it for others (docs/DESIGN.md, "Table folders"):
//
//   <Table>.vpx, <Table>.directb2s   the table and its backglass (local files)
//   <Table>.ini                      VPX's settings for the table (a project file, in git)
//   <Table>.ppuc.yaml                which game plays in place of the table's ROM (custom games)
//   ppuc/<game>/                     the variant's game folder: game.yaml, io-boards.yaml,
//                                    ppuc.ini, rules/, scoreboard/, music/ (music: local files)
//   pinmame/roms/, pinmame/altsound/<rom>/   PinMAME's files: the ROM and the AltSound pack, local
//   pupvideos/<rom>/                 the PUP pack (local files)
//
// Local files are what a game plays with but a repository does not keep: the table, its
// backglass, the ROM (the manufacturer's), the PUP and AltSound packs and the music. In the project they are assets as any
// other (the variant's own under project/media/variants/<id>/, the machine's at their place); a
// project folder keeps them in tables/ beside project/, not among its own files: a variant's in
// its table folder, the machine's in tables/shared/ at their game folder paths. tables/ ignores
// itself for git.

inline constexpr const char* kTablesFolder = "tables";
inline constexpr const char* kSharedTable = "shared";

// Whether a file of a game folder (its path there) is a local file.
[[nodiscard]] bool isLocalFile(const std::string& gamePath);
// Where a file of the game folder named `gameName` lies in its table folder.
[[nodiscard]] std::string tablePath(const std::string& gamePath, const std::string& gameName);
// The game folder path of a local file at `path` in the table folder; nothing for any other file.
[[nodiscard]] std::optional<std::string> localGamePath(const std::string& path,
                                                       const std::string& gameName);

// The tables folder of a project: tables/ in a project folder, "<name> tables/" beside a project
// file.
[[nodiscard]] std::filesystem::path tablesFolder(const std::filesystem::path& project);
// The name of a variant's table folder (variantFolderName()); its game folder in it is
// ppuc/<variantGameName()>/.
[[nodiscard]] std::string tableFolderName(const model::Game& game, const model::Component& variant);

// The .vpx tables in a table folder, by name.
[[nodiscard]] std::vector<std::filesystem::path> tablesIn(const std::filesystem::path& folder);

// Writes a variant's table folder: its game folder in ppuc/<game>/ (exportForDistribution()), the
// files PinMAME, PUP and B2S look for at their places, and for a custom game <Table>.ppuc.yaml
// beside each table. What else is in the folder is left alone (VPX's NVRAM, the game's state/).
// `written`, when given, receives the table folder paths of the files written there.
[[nodiscard]] ExportResult writeTable(const model::Game& game, const std::string& variantId,
                                      const std::filesystem::path& folder,
                                      std::vector<std::string>* written = nullptr);

// Writes the table folder, then zips it for others: one folder of the table folder's name in the
// zip, holding what writeTable() wrote there and nothing else -- not what a machine or VPX writes
// while playing (state/, NVRAM, logs, <Table>.info), not a file the project does not know (a
// backup copy of the table), and not the ROM.
[[nodiscard]] ExportResult exportTablePackage(const model::Game& game, const std::string& variantId,
                                              const std::filesystem::path& folder,
                                              const std::filesystem::path& zip);

// For a project folder's save and open (project/ProjectFile.cpp).
// The local files of a project folder found in its tables/, added to the game's assets.
void readLocalFiles(model::Game& game, const std::filesystem::path& project);
// Writes every variant's table folder and the machine's local files into the project folder's
// tables/, removes the local files the project no longer has, and points the assets at their
// new place. `step` is told when each table folder, the machine's local files and the clean-up
// begin: folderSteps() in ProjectFile.cpp counts them.
[[nodiscard]] SaveResult writeLocalFiles(model::Game& game, const std::filesystem::path& project,
                                         const std::function<void(text::Message)>& step = {});

} // namespace ppucconfig::project
