#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "runtime/PackFiles.h"

namespace ppucconfig::runtime {

// A PUP pack's three tables, as VPX's PUP plugin reads them (plugins/pup: PUPScreen.cpp,
// PUPPlaylist.cpp, PUPTrigger.cpp), for the pack editor. The columns are read by position, not
// by the header's names; the header is the first line and only skipped.
//
// What PPUC games use (ppuc's lua/kit/0145-kit-media.lua, Trinity's pup/README.md): a few
// screens, one playlist per folder of videos, and triggers "D<n>" that the rules fire with
// ppuc.pupTrigger("D", n, 1). The editor edits the fields; everything else of the pack (its
// videos, fonts, other files) stays as it is, and so does every line nobody changed.

enum PupTriggerColumn : std::size_t {
    kTriggerId = 0,
    kTriggerActive,
    kTriggerDescription,
    kTriggerTrigger,
    kTriggerScreen,
    kTriggerPlaylist,
    kTriggerFile,
    kTriggerVolume,
    kTriggerPriority,
    kTriggerLength,
    kTriggerCounter,
    kTriggerRestSeconds,
    kTriggerAction,
    kTriggerDefaults,
    kTriggerColumns,
};

enum PupPlaylistColumn : std::size_t {
    kPlaylistScreen = 0,
    kPlaylistFolder,
    kPlaylistDescription,
    // "AlphaSort" in the header; VPX takes 1 as "play the files in a random order".
    kPlaylistRandom,
    kPlaylistRestSeconds,
    kPlaylistVolume,
    kPlaylistPriority,
    kPlaylistColumns,
};

enum PupScreenColumn : std::size_t {
    kScreenNumber = 0,
    kScreenDescription,
    // The playlist and file the screen shows in the background from the start.
    kScreenPlaylist,
    kScreenFile,
    // "Loopit" in the header; VPX takes 1 as a transparent screen.
    kScreenTransparent,
    // "Active" in the header: Show, ForceON, ForcePoP, ForceBack, ForcePopBack, MusicOnly, Off.
    kScreenMode,
    // "Priority" in the header; VPX takes it as the screen's volume.
    kScreenVolume,
    // "<parent screen>,<x>,<y>,<width>,<height>", percent of the parent screen.
    kScreenCustomPos,
    kScreenColumns,
};

inline constexpr const char* kPupScreensFile = "screens.pup";
inline constexpr const char* kPupPlaylistsFile = "playlists.pup";
inline constexpr const char* kPupTriggersFile = "triggers.pup";

struct PupPack {
    // "pup/pupvideos/<name>/".
    std::string folder;
    PackCsv screens;
    PackCsv playlists;
    PackCsv triggers;
    // The pack's files, relative to its folder.
    std::vector<std::string> files;
};

// The pack in `folder` of the game's assets (paths in the game folder); a file it lacks is new
// and empty, with the header PUP's packs have.
[[nodiscard]] PupPack readPupPack(const std::vector<model::Asset>& assets,
                                  const std::string& folder);
// A new pack: the three files with their headers and the Backglass screen (2).
[[nodiscard]] PupPack newPupPack(const std::string& folder);
// The files that changed, as assets of bytes.
[[nodiscard]] std::vector<model::Asset> changedPupFiles(const PupPack& pack);

// The play actions (the column "Loop") and the screen modes VPX knows.
[[nodiscard]] const std::vector<std::string_view>& pupPlayActions();
[[nodiscard]] const std::vector<std::string_view>& pupScreenModes();

// The playlists' folders, in the order of playlists.pup.
[[nodiscard]] std::vector<std::string> pupPlaylistFolders(const PupPack& pack);
// The files of a playlist's folder (its name's case ignored), relative to that folder.
[[nodiscard]] std::vector<std::string> pupPlaylistFiles(const PupPack& pack,
                                                        const std::string& playlist);
// The screens' numbers, in the order of screens.pup.
[[nodiscard]] std::vector<std::string> pupScreenNumbers(const PupPack& pack);

// A new trigger after the last one, its ID and its "D<n>" one more than the highest there are,
// on the playlist's screen; its line in the triggers' `lines`.
std::size_t addPupTrigger(PupPack& pack, const std::string& playlist = {},
                          const std::string& file = {});
// A new playlist for a folder of the pack, on the screen; its line.
std::size_t addPupPlaylist(PupPack& pack, const std::string& folder, const std::string& screen);
// A new screen, the next number after the highest; its line.
std::size_t addPupScreen(PupPack& pack);

// What a field may hold: PUP's reader has no way to keep a '"' in a field.
[[nodiscard]] std::string pupFieldText(std::string_view text);

// What VPX would leave out or do otherwise than the pack seems to say.
[[nodiscard]] std::vector<PackIssue> checkPupPack(const PupPack& pack);

} // namespace ppucconfig::runtime
