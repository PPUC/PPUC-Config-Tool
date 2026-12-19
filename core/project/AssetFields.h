#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::project {

// The files a machine plays with that never go into git: the VPX table, its B2S backglass, the
// PUP pack, the AltSound pack and the ROM. Each is chosen the same way, a default on the machine
// and a variant's own in its place (docs in handbook chapter 04, "Assets: default and per
// variant"):
//
// - A field of the machine (its default) and of a variant: a path, relative to the project's
//   folder where the file lies in it (a copy in tables/vpx-tables/, project/TableFolder.h), else
//   absolute; on a variant also false: deactivated, none for this variant whatever the machine
//   has.
// - What a variant plays with, the first of: its field (false: none); its own files of the kind
//   (the project's local files, project/TableFolder.h: a <Table>.vpx or .directb2s beside its
//   table, an AltSound, PUP or ROM file imported on its Media page); the machine's field; the
//   machine's own files of the kind. A custom game (engine script) has no ROM unless it says so.
// - Where it goes when a game or table folder is written: a table and its backglass at the
//   table folder's top (the backglass named after the table, as VPX finds it), the ROM as
//   pinmame/roms/<ROM>.zip, the AltSound pack's files below pinmame/altsound/<ROM>/, the PUP
//   pack's below pup/pupvideos/<ROM>/ (in a table folder pupvideos/<ROM>/): the places the
//   variant's own files have, so the game folder ppuc reads is the same as with them.
enum class AssetKind { VpxTable, Backglass, PupPack, AltSoundPack, Rom };

struct AssetKindInfo {
    AssetKind kind;
    // The field of the machine and of a variant.
    const char* key;
    // A folder (a pack) or a file.
    bool folder;
    // A file's extension, lower case, with its dot.
    const char* extension;
};
[[nodiscard]] const std::array<AssetKindInfo, 5>& assetKinds();
[[nodiscard]] const AssetKindInfo& assetKindInfo(AssetKind kind);

// Whether a game folder path (a variant's below its files' prefix, the machine's as it is) is a
// file of the kind.
[[nodiscard]] bool isAssetOfKind(const std::string& gamePath, AssetKind kind);

enum class AssetSource { None, Deactivated, VariantField, VariantFiles, MachineField, MachineFiles };

struct ResolvedAsset {
    AssetSource source = AssetSource::None;
    // The file or folder a field names (VariantField, MachineField).
    std::optional<std::filesystem::path> path;
    // Whether that file or folder is there.
    bool found = false;
    // The game folder paths of the files (VariantFiles, MachineFiles), as the assets have them.
    std::vector<std::string> files;
};

// A field of the kind on the component: the path it names (relative against `project`), or
// nothing; `deactivated` when it is false.
[[nodiscard]] std::optional<std::filesystem::path>
assetFieldPath(const model::Component& component, AssetKind kind,
               const std::optional<std::filesystem::path>& project, bool* deactivated = nullptr);

// What the component plays with of the kind: a variant as above; the machine its field, else
// its own files.
[[nodiscard]] ResolvedAsset resolveAsset(const model::Game& game, const std::string& componentId,
                                         AssetKind kind,
                                         const std::optional<std::filesystem::path>& project);

// The ROM name the packs and the ROM of a variant go by: its own, else the ROM variant's.
[[nodiscard]] std::string assetRomName(const model::Game& game, const model::Component& variant);

// The game with the variant's chosen files as the variant's own files, for writing its game or
// table folder: a field's file or the files of a field's folder at their places (above), the
// files of a kind a field or Deactivated replaces taken out, the machine's as the variant's.
[[nodiscard]] model::Game withAssetFields(const model::Game& game, const std::string& variantId,
                                          const std::optional<std::filesystem::path>& project);

// What is wrong with a variant's ROM: a ROM file not named after the ROM (PinMAME looks for
// <ROM>.zip; written, it takes that name), a ROM variant without one. Nothing when all is well.
[[nodiscard]] std::optional<text::Message>
romProblem(const model::Game& game, const std::string& variantId,
           const std::optional<std::filesystem::path>& project);

} // namespace ppucconfig::project
