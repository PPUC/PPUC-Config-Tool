#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "model/Game.h"
#include "runtime/PupConvert.h"
#include "text/Message.h"

namespace ppucconfig::runtime {

// A PUP pack as it is downloaded: a zip (or its unpacked folder) that is not ready to use. What
// such packs usually hold, after PinUP's own conventions (the Ghostbusters pack "GB1080p" is the
// example the import was built from):
//
// - one or more pack folders, each with screens.pup: here spagb_100 with only the .pup files and
//   PuPCapture (the DMD images the triggers match, for PinUP's dmddevicePUP) and spagb_100b2s
//   with the media, the same .pup files and PuPCapture again;
// - layout options in PuP-Pack_Options/<option>/ (other screens.pup, playlists.pup,
//   triggers.pup), and a Windows batch file per option that copies them over the pack's own;
// - a readme with Windows installation steps.
//
// The import takes the pack with the media, applies one option the way its batch file would
// (which is read, never run: only plain copy and xcopy lines from the option's folder are
// understood, everything else is listed), adds PuPCapture from a sibling pack when the media
// pack lacks it, and names the pack after the ROM the machine runs.

struct PupPackOption {
    // The option's folder name, "Option 3 - BG and Topper Seperate".
    std::string name;
    // Relative to the pack's folder, with '/'.
    std::string folder;
    // The batch file that applies it, relative to the pack's folder; empty when there is none
    // (the folder's files are then copied over the pack as they are).
    std::string script;
    // Copies the script makes: a file of the option's folder (relative to it) onto the pack
    // (relative to the pack's folder).
    std::vector<std::pair<std::string, std::string>> copies;
    // Script lines that are no plain copy from the option's folder: shown, never run.
    std::vector<std::string> unknownLines;
    // The windows the option shows its screens in (from its screens.pup).
    std::vector<PupWindow> windows;
};

struct PupPackCandidate {
    // Relative to the source, with '/' and a trailing '/'; "" for a pack at the top.
    std::string folder;
    // The folder's own name ("spagb_100b2s").
    std::string name;
    std::size_t mediaFiles = 0;
    bool hasCapture = false;
};

struct PupPackSource {
    std::filesystem::path origin;
    bool zip = false;
    // Every file, the path relative to the source (the zip's entry name).
    std::vector<model::Asset> assets;
    std::vector<PupPackCandidate> packs;
    // The pack with the media, an index into `packs`; -1 when there is none.
    int chosen = -1;
    // A sibling pack folder whose PuPCapture the chosen one lacks; empty when not needed.
    std::string captureFrom;
    std::vector<PupPackOption> options;
    // The readme's text, if the source has one.
    std::string readme;
    // The pack folder's name, without a "b2s" ending a PinUP B2S pack has.
    std::string suggestedName;
    std::vector<text::Message> notes;

    [[nodiscard]] bool usable() const { return chosen >= 0; }
};

// A zip or a folder, read without unpacking the media.
[[nodiscard]] PupPackSource readPupPackSource(const std::filesystem::path& zipOrFolder);

// The chosen pack's files as assets under "<name>/", with the option applied (none: as it is)
// and PuPCapture from the sibling where needed: what convertPupPackAssets() and readPupPack()
// take, with folder "<name>/". Option folders, batch files and the readme are left out.
[[nodiscard]] std::vector<model::Asset> pupPackAssets(const PupPackSource& source,
                                                      const PupPackOption* option,
                                                      const std::string& name);

// The windows a pack's screens.pup shows screens in.
[[nodiscard]] std::vector<PupWindow> pupPackWindows(const PupPack& pack);

} // namespace ppucconfig::runtime
