#include "TestSupport.h"
#include "io/Json.h"
#include "io/Yaml.h"
#include "lsp/LuaWorkspace.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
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

// The kit and the add-ons the game names are the server's libraries; a name that is a path is not.
void testKitAddons()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game& game = *imported.game;
    const std::string rule = game.ofKind(ComponentKind::Rule).front()->id;
    value::Value addons = value::Value::list();
    addons.push(value::Value::string("video"));
    addons.push(value::Value::string("../elsewhere"));
    value::Value gameYaml = value::Value::map();
    gameYaml.set("kit", value::Value::boolean(true));
    gameYaml.set("kitAddons", std::move(addons));
    game.game().fields.set(runtime::kGameGameYaml, std::move(gameYaml));

    test::TemporaryFolder kit;
    std::filesystem::create_directories(kit.path() / "addons" / "video");
    std::filesystem::create_directories(kit.path() / "elsewhere");
    const lsp::Workspace workspace = lsp::luaWorkspace(game, rule, kit.path());
    const lsp::WorkspaceFile* settings = fileAt(workspace, ".luarc.json");
    expect(settings != nullptr, "the server's settings");
    const std::string text = settings ? settings->text : std::string();
    expect(text.find("addons/video") != std::string::npos, "the add-on is a library: " + text);
    expect(text.find("elsewhere") == std::string::npos, "a path is not an add-on: " + text);
}

} // namespace

void runLspTests()
{
    testDefinitions();
    testWorkspace();
    testKitAddons();
}
