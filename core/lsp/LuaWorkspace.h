#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "model/Game.h"

namespace ppucconfig::lsp {

// The rules of a game as lua-language-server sees them (docs/DESIGN.md, 6.1 "Lua support"): a folder
// with every rule that runs in one variant under the file name ppuc loads it by, a definition
// file of ppuc's API, and the server's settings. ppuc runs a game's rules in one Lua state, so
// they are one workspace: what one rule defines, the others may use.

// Whether a game's rules (a resolved variant's) run on PPUC's game kit: game.yaml's kit: true.
[[nodiscard]] bool usesKit(const model::Game& resolved);

struct WorkspaceFile {
    // Relative to the workspace, with forward slashes: "rules/0600-mode-river.lua".
    std::string path;
    std::string text;
    // The rule it is, empty for the definition file and the settings.
    std::string ruleId;
};

struct Workspace {
    // The variant the rules are of: the rule's first, or the default.
    std::string variantId;
    std::vector<WorkspaceFile> files;
};

// The workspace of the variant `ruleId` runs in (any rule of the game when it is empty).
// `kitFolder` is PPUC's game kit (ppuc's lua/kit), added as a library when the variant's
// game.yaml says kit: true and the folder is known; it is not copied. The kit add-ons the variant
// names are files of the workspace at addons/<name>/, as its game folder carries them.
[[nodiscard]] Workspace luaWorkspace(const model::Game& game, const std::string& ruleId,
                                     const std::filesystem::path& kitFolder = {});

// The definition file of ppuc's API (model/LuaApi.h), in LuaLS's annotations: the tables
// ppuc, ppuc.game and ppuc.dmd with their functions and handlers.
[[nodiscard]] std::string ppucDefinitions();

// Writes the files into `folder`: a file whose text is the same is not written again, and a rule
// file the workspace no longer has is removed. Returns the files written or removed.
std::vector<std::string> writeWorkspace(const Workspace& workspace,
                                        const std::filesystem::path& folder);

// The rule a workspace file is, by its path; empty for any other.
[[nodiscard]] std::string ruleOfFile(const Workspace& workspace, const std::string& path);
// The workspace path of a rule; empty when it is not in the workspace.
[[nodiscard]] std::string fileOfRule(const Workspace& workspace, const std::string& ruleId);

} // namespace ppucconfig::lsp
