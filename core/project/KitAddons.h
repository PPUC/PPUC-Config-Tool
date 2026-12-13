#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"
#include "runtime/Variants.h"
#include "text/Message.h"

namespace ppucconfig::project {

// Add-ons of PPUC's Lua game kit (ppuc's lua/README.md, "Add-ons"): a folder of Lua files on the
// kit's API with its manifest addon.yaml (name, version, title, author, license, requires.kit),
// written by PPUC or by others. ppuc ships the kit alone; a game carries the add-ons it uses in
// its game folder (addons/<name>/) and names them in game.yaml (kitAddons: [video]).
//
// A project keeps each add-on once, as project media under project/media/addons/<name>/ (in a
// project folder: files in git with the game); a variant that names it in gameYaml.kitAddons gets
// it in its game folder at addons/<name>/ (runtime::resolveVariant()), so every save, table
// folder and export carries it.

inline constexpr const char* kProjectAddonsFolder = runtime::kKitAddonsFolder;

struct KitAddon {
    std::string name;
    std::string version;
    std::string title;
    std::string description;
    std::string author;
    std::string license;
    std::string url;
    // The lowest API level of the kit it needs (requires.kit); 0 when it says none.
    int64_t requiresKit = 0;
    // Its files, relative to its folder ("addon.yaml", "0200-kit-video.lua"), sorted.
    std::vector<std::string> files;
};

// Whether a name is an add-on's: letters, digits, '-' and '_', as ppuc takes them.
[[nodiscard]] bool isKitAddonName(const std::string& name);

// The add-ons the project holds, by name.
[[nodiscard]] std::vector<KitAddon> projectKitAddons(const model::Game& game);
[[nodiscard]] std::optional<KitAddon> projectKitAddon(const model::Game& game,
                                                      const std::string& name);

// The add-ons a variant names (gameYaml.kitAddons), in their order.
[[nodiscard]] std::vector<std::string> variantKitAddons(const model::Component& variant);
// Names the add-on in the variant (after the others) or takes it out.
void setVariantKitAddon(model::Component& variant, const std::string& name, bool used);

// The API level of a kit folder (ppuc's lua/kit): `version` in its kit.yaml; 0 when it has none.
[[nodiscard]] int64_t kitVersion(const std::filesystem::path& kitFolder);

struct KitAddonResult {
    bool ok = false;
    text::Message error;
    // The add-on as it is in the project now.
    KitAddon addon;
    // The version it replaced; empty when it is new to the project.
    std::string replaced;
};

// Adds an add-on to the project from a folder or a zip (its files at the top, or in one folder),
// or replaces the project's of the same name: reads and checks its manifest (a name, a version,
// nothing but plain relative files, at least one .lua), and with `kitLevel` above 0 refuses one
// that needs a newer kit. With a `variant` the add-on is named in it too. The files are read into
// memory: an add-on is text.
[[nodiscard]] KitAddonResult addKitAddon(model::Game& game, const std::filesystem::path& source,
                                         model::Component* variant, int64_t kitLevel = 0);

// Removes an add-on from the project; refused (false, `error` says which) while a variant names
// it.
[[nodiscard]] bool removeKitAddon(model::Game& game, const std::string& name, text::Message& error);

} // namespace ppucconfig::project
