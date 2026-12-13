#include "TestSupport.h"
#include "io/Json.h"
#include "io/Yaml.h"
#include "lsp/LuaWorkspace.h"
#include "runtime/GameFolderImport.h"
#include "project/KitAddons.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "validate/LuaCheck.h"

using namespace ppucconfig;
using model::ComponentKind;
using test::expect;

namespace {

const lsp::WorkspaceFile* fileAt(const lsp::Workspace& workspace, const std::string& path)
{
    for (const lsp::WorkspaceFile& file : workspace.files) {
        if (file.path == path) {
            return &file;
        }
    }
    return nullptr;
}

void testDefinitions()
{
    const std::string text = lsp::ppucDefinitions();
    expect(text.rfind("---@meta", 0) == 0, "a definition file");
    expect(text.find("function ppuc.pulseCoil(number, durationMs) end") != std::string::npos,
           "ppuc's functions with their parameters");
    expect(text.find("---@param durationMs? any\nfunction ppuc.setState(name, durationMs) end") !=
               std::string::npos,
           "an optional parameter is marked");
    expect(text.find("function ppuc.onSwitchChanged(") != std::string::npos, "and the handlers");
    expect(!validate::luaSyntaxError(text), "the definitions are Lua");
    expect(text.find("---@param fn function\nfunction ppuc.after(delayMs, fn) end") !=
               std::string::npos,
           "a callback parameter gets a name Lua allows");
}

void testWorkspace()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game& game = *imported.game;
    const std::string rule = game.ofKind(ComponentKind::Rule).front()->id;

    const lsp::Workspace workspace = lsp::luaWorkspace(game, rule);
    const std::string path = lsp::fileOfRule(workspace, rule);
    expect(path == "rules/0010-attract.lua", "the rule under the name ppuc loads it by: " + path);
    expect(lsp::ruleOfFile(workspace, path) == rule, "and back");
    const lsp::WorkspaceFile* settings = fileAt(workspace, ".luarc.json");
    expect(settings && io::parseJson(settings->text).error.empty() &&
               settings->text.find("Lua 5.4") != std::string::npos,
           "the server's settings, as JSON");
    expect(fileAt(workspace, "library/ppuc.lua") != nullptr, "the definition file");

    test::TemporaryFolder folder;
    std::vector<std::string> changed = lsp::writeWorkspace(workspace, folder.path());
    expect(changed.size() == workspace.files.size(), "every file written the first time");
    expect(lsp::writeWorkspace(workspace, folder.path()).empty(), "nothing written again");

    // A rule that is gone is removed from the folder.
    lsp::Workspace fewer = workspace;
    fewer.files.erase(fewer.files.begin());
    changed = lsp::writeWorkspace(fewer, folder.path());
    expect(changed.size() == 1 && changed.front() == path &&
               !std::filesystem::exists(folder.path() / "rules" / "0010-attract.lua"),
           "a rule no longer there is removed");
}

// The kit add-ons the variant names are files of the workspace, as its game folder carries them.
void testKitAddons()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game& game = *imported.game;
    const std::string rule = game.ofKind(ComponentKind::Rule).front()->id;
    for (const auto& [path, text] : std::vector<std::pair<std::string, std::string>>{
             {"project/media/addons/video/addon.yaml", "name: video\nversion: 1.0.0\n"},
             {"project/media/addons/video/0200-kit-video.lua", "kit.video = {}\n"},
             {"project/media/addons/other/0200-other.lua", "-- not used\n"}}) {
        model::Asset asset;
        asset.path = path;
        asset.bytes = std::make_shared<const std::string>(text);
        game.assets().push_back(std::move(asset));
    }
    project::setVariantKitAddon(*game.find(runtime::defaultVariant(game)->id), "video", true);

    const lsp::Workspace workspace = lsp::luaWorkspace(game, rule);
    const lsp::WorkspaceFile* lua = fileAt(workspace, "addons/video/0200-kit-video.lua");
    expect(lua && lua->text == "kit.video = {}\n", "the add-on's Lua is in the workspace");
    expect(!fileAt(workspace, "addons/video/addon.yaml"), "its manifest is not");
    expect(!fileAt(workspace, "addons/other/0200-other.lua"), "an add-on the variant does not use is not");

    // Written, then gone again when the variant stops using it.
    test::TemporaryFolder folder;
    (void)lsp::writeWorkspace(workspace, folder.path());
    expect(std::filesystem::exists(folder.path() / "addons" / "video" / "0200-kit-video.lua"), "written");
    project::setVariantKitAddon(*game.find(runtime::defaultVariant(game)->id), "video", false);
    (void)lsp::writeWorkspace(lsp::luaWorkspace(game, rule), folder.path());
    expect(!std::filesystem::exists(folder.path() / "addons" / "video" / "0200-kit-video.lua"),
           "and removed");
}

} // namespace

void runLspTests()
{
    testDefinitions();
    testWorkspace();
    testKitAddons();
}
