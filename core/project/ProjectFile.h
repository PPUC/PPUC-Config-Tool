#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::runtime {
struct PupLayout;
} // namespace ppucconfig::runtime

namespace ppucconfig::project {

// The project file ("<name>.ppuc"): one zip archive holding a game folder ppuc-pinmame can run
// and, beside it, the project the editor reads (docs/DESIGN.md, "The project file").
//
// Entries:
//   io-boards.yaml, game.yaml, ppuc.ini, rules/*.lua
//                    the runtime part, generated from project/ on every save
//                    (runtime/RuntimePart.h); never read back while project/ is there.
//   everything else outside project/ and team/
//                    assets: ROMs, translites, music, packs, copied as they are.
//                    A project folder keeps the local files among them (the table, packs,
//                    music) in tables/ instead (project/TableFolder.h).
//   project/manifest.json
//                    format (kProjectFormatName), formatVersion (a reader refuses a newer
//                    one), toolVersion, projectId, generated (per generated file its content
//                    hash, by which an edit made outside the tool is noticed).
//   project/game.json
//                    the game component.
//   project/order.json
//                    components: the IDs of all other components, in their order.
//   project/<folder>/<id>.json
//                    one component each (model::kindFolder()): id, kind, revision, author,
//                    modified (UTC ms), hash (16 hex digits), fields.
//   project/<folder>/<id>.<name>
//                    a component's attachments: a rule's "lua" and "blockly.json".
//   team/            reserved for team projects.
inline constexpr const char* kProjectFormatName = "PPUC config tool project";
inline constexpr int64_t kProjectFormatVersion = 1;
inline constexpr const char* kProjectExtension = ".ppuc";

// How far a save is: `done` of `total` steps are finished, and `step` is what it does now. The
// total is known before the first step and does not change; the last report has done == total.
struct SaveProgress {
    int done = 0;
    int total = 0;
    text::Message step;
};

struct SaveOptions {
    // Written into the manifest, for people and support.
    std::string toolVersion;
    // Who saves: written as the author of every component whose content changed.
    std::string author;
    // The time of the save in UTC milliseconds; 0 takes the clock.
    int64_t nowMs = 0;
    // Told of each step of the save, on the thread that saves: a step is a generated part, an
    // asset, the components, a table folder. Empty for none.
    std::function<void(const SaveProgress&)> progress;
};

struct SaveResult {
    bool ok = false;
    std::string error;
    // What the runtime part could not say as the project does (RuntimePart::issues).
    std::vector<std::string> issues;
    // How many components got a new revision.
    int stamped = 0;
    // The error and the issues as messages, for the window to translate.
    text::Message errorText;
    std::vector<text::Message> issueTexts;

    void setError(text::Message message);
    void addIssue(text::Message message);
};

// Writes the project file through a temporary file beside it, then replaces the file. Gives
// changed components a new revision, and the assets their new place in the written file.
// A path without the .ppuc extension is a project folder: the same entries as files, written
// into the folder (docs/DESIGN.md, 4.3). Files of the folder that are not the project's are left
// alone; a non-empty folder that holds no project is refused.
SaveResult saveProject(model::Game& game, const std::filesystem::path& path,
                       const SaveOptions& options);

struct OpenResult {
    std::optional<model::Game> game;
    // Why it was not opened, or what to know about what was opened.
    std::vector<std::string> messages;
    // True when there was no project part: a game folder (zipped or not) was imported.
    bool imported = false;
    // The same as messages, for the window to translate.
    std::vector<text::Message> messageTexts;
    // The project was brought up to date on opening (settings of an older layout taken out):
    // what is open differs from the file until it is saved.
    bool changed = false;

    void add(text::Message message) { text::add(messages, messageTexts, std::move(message)); }
};

// A project file, a project folder, a zipped game folder or a game folder.
[[nodiscard]] OpenResult openProject(const std::filesystem::path& path);

// A PUP pack an export to a machine left to be converted (runtime/PupConvert.h): its files among
// the game's assets, the pack's folder ("pup/pupvideos/<name>/") and where it goes.
struct PupPackExport {
    std::string folder;
    std::filesystem::path target;
    std::vector<model::Asset> assets;
};

struct ExportResult {
    bool ok = false;
    // The PUP packs left for converting, with a machine's PUP windows given (exportStartMenu()).
    std::vector<PupPackExport> pupPacks;
    std::string error;
    std::vector<std::string> issues;
    // The error and the issues as messages, for the window to translate.
    text::Message errorText;
    std::vector<text::Message> issueTexts;

    void setError(text::Message message);
    void addIssue(text::Message message);
};

// The runtime part alone, for distribution: no project/, no team/, no history. A target ending
// in ".zip" is written as a zip, anything else as a folder (a USB stick's game folder). An
// existing folder is updated: the generated files are replaced, rules/ holds the generated rules
// only, and everything else in it (a machine's state/) is left alone. `written`, when given,
// receives the paths in the game folder of the files written there.
// Whether a file of the project is the author's work on it and nothing a game plays with: a
// script that made a picture, a spreadsheet, a painting program's file. Kept in the project,
// left out of every export, a game folder and a table folder.
[[nodiscard]] bool isAuthoringFile(const std::string& path);

// Removes the author's files an earlier export copied into a game folder the tool names itself
// (a table folder's ppuc/<game>/), not from a folder the user picked.
void removeAuthoringFiles(const std::filesystem::path& gameFolder);

// With `pupLayout`, a folder export leaves the PUP packs out and lists them in
// ExportResult::pupPacks, to be converted for those windows.
ExportResult exportForDistribution(const model::Game& game, const std::filesystem::path& target,
                                   std::vector<std::string>* written = nullptr,
                                   const runtime::PupLayout* pupLayout = nullptr);

// The bytes of a file of the runtime part, from wherever it is (a zip, a file, memory); nothing
// when its source cannot be read any more.
[[nodiscard]] std::optional<std::string> readAsset(const model::Asset& asset);

// Copies an asset to a file, through a temporary file beside it, with the source file's time: not
// when the file is the asset's source, or a copy of it with the same size and time already.
[[nodiscard]] bool copyAssetFile(const model::Asset& asset, const std::filesystem::path& file);

[[nodiscard]] bool hasProjectExtension(const std::filesystem::path& path);

// The project folder a chosen folder means: the folder itself when it holds project/, else the
// one folder right below it that does (a game repository: PPUC_Game_Congo/Congo). Nothing when
// there is none, or more than one below it.
[[nodiscard]] std::optional<std::filesystem::path>
projectFolderIn(const std::filesystem::path& folder);

// What a project looks like on disk, to notice that another program changed it since it was
// opened or saved (Claude Code, git, ppuc-config, an editor): for a project file its size and
// time, for a project folder the name, size and time of every file under project/. Empty when
// there is nothing there.
[[nodiscard]] std::string diskStamp(const std::filesystem::path& path);

} // namespace ppucconfig::project
