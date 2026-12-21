#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "project/ProjectFile.h"

namespace ppucconfig::project {

// Exports of a project with variants (runtime/Variants.h, docs/VARIANTS.md).

// The game folder of one variant, to a folder or, for a target ending in .zip, a zip. The files
// the machine's and the variant's fields name (project/AssetFields.h; relative ones against
// `project`) go where the variant's own would.
[[nodiscard]] ExportResult exportVariant(const model::Game& game, const std::string& variantId,
                                         const std::filesystem::path& target,
                                         const std::optional<std::filesystem::path>& project = {});

// Every enabled variant into a games folder for ppuc-menu: a subfolder each
// (variantFolderName()), with the same io-boards.yaml, and its start menu card: the [Menu]
// title and order the variant does not set are filled in (the title from the variant, the order
// from its place). `folders` receives the subfolders' names.
// With `pupLayout` (runtime::machinePupLayout()), the PUP packs are left in
// ExportResult::pupPacks to be converted for the machine's windows (runtime/PupConvert.h).
[[nodiscard]] ExportResult exportStartMenu(const model::Game& game,
                                           const std::filesystem::path& gamesFolder,
                                           std::vector<std::string>* folders = nullptr,
                                           const std::optional<std::filesystem::path>& project = {},
                                           const runtime::PupLayout* pupLayout = nullptr);

// A custom game for Visual Pinball X: its game folder in ppuc/<name>/ beside the table, and
// <table>.ppuc.yaml beside it, which makes ppuc's VPX plugin play the game in place of the
// table's ROM (ppuc/docs/VPX_PLUGIN.md, "The table"). The ROM the table asks for, its AltSound
// hardware and the coin door switch are the original ROM variant's and the machine's. Only a
// variant with the script engine can be exported so.
[[nodiscard]] ExportResult exportForVpx(const model::Game& game, const std::string& variantId,
                                        const std::filesystem::path& table);

// The text of <table>.ppuc.yaml for a custom game: `gameFolder` (relative to the table's folder
// or absolute) and what exportForVpx() says of the ROM, the AltSound hardware and the coin door.
[[nodiscard]] std::string sideLoadYaml(const model::Game& game, const model::Component& variant,
                                       const std::string& gameFolder);

// The name of a variant's folder: the machine's title and the variant's (or its ROM), in lower
// case with dashes ("dirty-harry-trinity").
[[nodiscard]] std::string variantFolderName(const model::Game& game,
                                            const model::Component& variant);

// The name of a variant's game folder beside its table (ppuc/<name>/): the variant's own name in
// lower case with dashes ("trinity"), else the machine's. Inside a table folder it needs not to
// stand apart from other machines' games.
[[nodiscard]] std::string variantGameName(const model::Game& game,
                                          const model::Component& variant);

// The variant's name as the start menu shows it when its card has no title.
[[nodiscard]] std::string variantMenuTitle(const model::Game& game,
                                           const model::Component& variant);

} // namespace ppucconfig::project
