#pragma once

#include <string>
#include <vector>

#include "model/Game.h"

namespace ppucconfig::runtime {

// The project's library: every file the project holds (ROMs, packs, pictures, videos, sounds,
// music, backglasses, tables, documents), one entry each, a pack or a scoreboard as one entry
// for its folder. It is a view of the game's assets, kept where they are: the machine's at
// their game folder paths, a variant's own under project/media/variants/<id>/, the project's
// media under project/media/. The forms pick from it, and the library page says who uses what.

enum class AssetType {
    Rom,
    AltSound,
    Colorization,
    PupPack,
    Scoreboard,
    Backglass,
    Table,
    Image,
    Video,
    Audio,
    Document,
    Other,
};

// What an entry is to the game, by its place.
enum class AssetRole {
    Rom,
    Pack,
    Scoreboard,
    Translite,
    TransliteAttract,
    Backglass,
    Table,
    Music,
    SlideImage,
    MenuImage,
    // The original manual (model/Sources.h), a document of the project.
    Manual,
    // A handbook (runtime/Handbooks.h): the author's (the machine's), a variant's player handbook.
    Handbook,
    Document,
    ProjectPicture,
    File,
};

struct LibraryEntry {
    // Stable while the files stay where they are: the owner and the place.
    std::string id;
    AssetType type = AssetType::Other;
    AssetRole role = AssetRole::File;
    // The file's name, or the pack's folder.
    std::string name;
    // Empty: the machine's (or the project's media); else the variant's ID.
    std::string owner;
    // The place in the game folder: a file, or a folder ending in '/' (a pack, the scoreboard);
    // the project path for project media.
    std::string place;
    // The assets' paths in the project.
    std::vector<std::string> paths;
    // For a slide's picture: the slides showing it; for a menu image: the card's; for a
    // document: the sources it is (model/Sources.h); else empty.
    std::vector<std::string> usedBy;
};

[[nodiscard]] AssetType assetTypeOf(const std::string& path);
[[nodiscard]] std::vector<LibraryEntry> library(const model::Game& game);
// The assets of an entry, placed at `place` (a file, or a folder ending in '/' for a pack):
// the same sources under new paths, for using it somewhere else.
[[nodiscard]] std::vector<model::Asset> placedAt(const model::Game& game,
                                                 const LibraryEntry& entry,
                                                 const std::string& place);

} // namespace ppucconfig::runtime
