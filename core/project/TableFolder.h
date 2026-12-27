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
// The backglass the fields name (backglassOf(), relative values against `project`) is written
// beside each table as <Table>.directb2s.
[[nodiscard]] ExportResult writeTable(const model::Game& game, const std::string& variantId,
                                      const std::filesystem::path& folder,
                                      std::vector<std::string>* written = nullptr,
                                      const std::optional<std::filesystem::path>& project = {});

// Writes the table folder, then zips it for others: one folder of the table folder's name in the
// zip, holding what writeTable() wrote there and nothing else -- not what a machine or VPX writes
// while playing (state/, NVRAM, logs, <Table>.info), not a file the project does not know (a
// backup copy of the table), and not the ROM. Without the packs (PUP and AltSound), it is small:
// enough for someone who works on the rules.
enum class TablePacks { Included, LeftOut };
[[nodiscard]] ExportResult
exportTablePackage(const model::Game& game, const std::string& variantId,
                   const std::filesystem::path& folder, const std::filesystem::path& zip,
                   const std::optional<std::filesystem::path>& project = {},
                   TablePacks packs = TablePacks::Included);

// For a project folder's save and open (project/ProjectFile.cpp).
// The local files of a project folder found in its tables/, added to the game's assets.
void readLocalFiles(model::Game& game, const std::filesystem::path& project);
// Writes every variant's table folder and the machine's local files into the project folder's
// tables/, removes the local files the project no longer has, and points the assets at their
// new place. `step` is told when each table folder, the machine's local files and the clean-up
// begin: folderSteps() in ProjectFile.cpp counts them.
[[nodiscard]] SaveResult writeLocalFiles(model::Game& game, const std::filesystem::path& project,
                                         const std::function<void(text::Message)>& step = {});

// VPX tables a project takes its playfield from (the machine's and a variant's field
// vpxTable), and its B2S backglasses (field directb2s): either a copy in the project, in vpx-tables/ of its tables folder (ignored by git
// as all of tables/, and not a table folder of its own: nothing is played or exported from it),
// or a reference to a file where it is on the disk. The field holds a path relative to the
// project's folder where the file is in it, else an absolute one.
inline constexpr const char* kVpxTablesFolder = "vpx-tables";

// The folder a project's relative paths start from: the project folder, or the folder of a
// project file.
[[nodiscard]] std::filesystem::path projectBase(const std::filesystem::path& project);
// Where the project keeps its copies of VPX tables.
[[nodiscard]] std::filesystem::path vpxTablesFolder(const std::filesystem::path& project);
// The file a vpxTable value names; a relative one needs the project, else nothing.
[[nodiscard]] std::optional<std::filesystem::path>
tableFile(const std::string& value, const std::optional<std::filesystem::path>& project);
// The vpxTable value for a file: relative to the project's folder when it is in it.
[[nodiscard]] std::string tableValue(const std::filesystem::path& file,
                                     const std::optional<std::filesystem::path>& project);
// Whether a file is one of the project's copies (in vpx-tables/).
[[nodiscard]] bool isCopiedTable(const std::filesystem::path& file,
                                 const std::filesystem::path& project);
// Copies a table (or a pack's folder) into the project's vpx-tables/: the file or folder there,
// or nothing and `error`. One of that name and size already there is taken as it is; another of
// that name is kept, and the copy named "<name> (2).vpx".
[[nodiscard]] std::optional<std::filesystem::path>
copyTableIntoProject(const std::filesystem::path& file, const std::filesystem::path& project,
                     text::Message* error = nullptr);

// The fields that name such a file or folder (project/AssetFields.h): the VPX table, the B2S
// backglass, the PUP pack, the AltSound pack, the ROM.
inline constexpr const char* kTableFileKeys[] = {"vpxTable", "directb2s", "pupPack", "altsoundPack",
                                                 "romFile"};

// A component's vpxTable or directb2s as the project at `project` has it.
struct TableReference {
    std::string id;
    std::string key;
    std::filesystem::path file;
    // A copy in the project (vpx-tables/), or in another place of its tables folder (a
    // variant's table folder, which every save writes).
    bool inProject = false;
    bool found = false;
};
[[nodiscard]] std::vector<TableReference>
tableReferences(const model::Game& game, const std::optional<std::filesystem::path>& project);

// For a project saved to a new place, `to`, from `from` (none: never saved): copies its own
// tables (vpx-tables/) along and, with `embed`, a copy of each table referenced outside it; the
// vpxTable values that change, by component. A reference not embedded is kept as an absolute
// path. `errors` receives the tables that could not be copied: their values are left.
struct TableMove {
    struct Change {
        std::string id;
        std::string key;
        std::string value;
    };
    std::vector<Change> values;
    std::vector<text::Message> errors;
};

// The B2S backglass a variant's table plays with, from the fields directb2s: the variant's, else
// (when the variant has no <Table>.directb2s of its own among its files) the machine's. VPX and
// its B2S plugin, which ppuc loads, find a backglass by the table's name: writeTable() puts it
// beside each table of the folder as <Table>.directb2s. Nothing when no field names a file
// that is there.
[[nodiscard]] std::optional<std::filesystem::path>
backglassOf(const model::Game& game, const std::string& variantId,
            const std::optional<std::filesystem::path>& project);
[[nodiscard]] TableMove moveTables(const model::Game& game,
                                   const std::optional<std::filesystem::path>& from,
                                   const std::filesystem::path& to, bool embed);

} // namespace ppucconfig::project
