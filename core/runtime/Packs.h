#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::runtime {

// AltSound and PUP packs, which come as zip archives, unpacked into the game folder where
// ppuc and PinMAME look for them, as config-tool's extractReferencedArchives() did:
//
// - an AltSound pack into pinmame/altsound/<rom>/;
// - a colorization (Serum) into pinmame/altcolor/<rom>/;
// - a PUP pack into pup/pupvideos/<its folder>/, or pup/pupvideos/<rom>/ when it has none.
//
// A pack that wraps everything in one folder is unwrapped (AltSound) or keeps that folder's name
// (PUP: pack authors name it for the ROM, and PUP looks it up by name). macOS's __MACOSX and
// .DS_Store are left out. An archive with an entry that leaves the folder is refused whole.

enum class PackKind {
    AltSound,
    Pup,
    // A colorization (Serum's .cRZ/.cROM, or VNI/PAL), into pinmame/altcolor/<rom>/.
    AltColor,
};

struct PackPlan {
    // Why the archive is refused; empty when it is not.
    std::string error;
    // The same as a message, for the window to translate.
    text::Message errorText;
    // The folder of the game folder the pack goes in, with a trailing slash.
    std::string folder;
    // Each entry of the archive and its path in the game folder.
    std::vector<std::pair<std::string, std::string>> files;
};

[[nodiscard]] PackPlan planPack(PackKind kind, const std::string& rom,
                                const std::vector<std::string>& entries);

struct PackResult {
    std::string error;
    // The same as a message, for the window to translate.
    text::Message errorText;
    std::string folder;
    // Read from the archive when the project is saved; nothing is unpacked into memory.
    std::vector<model::Asset> assets;
};

// The pack's files as assets of the game, read from the zip when the project is saved: the zip
// has to stay where it is until then.
[[nodiscard]] PackResult packFromZip(PackKind kind, const std::string& rom,
                                     const std::filesystem::path& zip);
// The same for a pack that is a folder already, as VPX's table folders and pack collections
// keep them: the folder is the pack, named as it is. Read from there when the project is saved.
[[nodiscard]] PackResult packFromFolder(PackKind kind, const std::string& rom,
                                        const std::filesystem::path& folder);
// The same for a zip in memory (config-tool's content export inlines its files): its files are
// unpacked into memory.
[[nodiscard]] PackResult packFromBytes(PackKind kind, const std::string& rom,
                                       const std::string& zipBytes);

// The packs of a game: the folders of pinmame/altsound/ and pup/pupvideos/ with files in them.
struct PackFolder {
    PackKind kind = PackKind::AltSound;
    std::string folder;
    std::size_t files = 0;
};
[[nodiscard]] std::vector<PackFolder> packFolders(const model::Game& game);
[[nodiscard]] bool isPackFile(const std::string& path);

// The game's ROM name, as ppuc.ini's [Game] Rom has it; empty when it has none.
[[nodiscard]] std::string gameRom(const model::Game& game);

} // namespace ppucconfig::runtime
