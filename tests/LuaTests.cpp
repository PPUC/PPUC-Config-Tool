// The rules' Lua: the syntax check, the scan for ppuc's API, the checks on a game's rules, and
// that the API table names what ppuc registers.

#include <filesystem>
#include <optional>
#include <regex>
#include <set>
#include <string>

#include "TestSupport.h"
#include "edit/History.h"
#include "io/Yaml.h"
#include "model/LuaApi.h"
#include "runtime/GameFolderImport.h"
#include "validate/LuaCheck.h"
#include "validate/Validation.h"

using namespace ppucconfig;
using test::expect;

namespace {

void syntaxCheck()
{
    expect(!validate::luaSyntaxError("function ppuc.onSwitchChanged(n, s)\nend\n"),
           "a handler compiles");
    expect(!validate::luaSyntaxError(""), "an empty rule compiles");
    // Lua 5.5 keeps `global` a name by default (LUA_COMPAT_GLOBAL), as ppuc's does.
    expect(!validate::luaSyntaxError("local global = 1\n"), "global is a name");

    const auto error = validate::luaSyntaxError("if x then\n  y = (\nend\n");
    expect(error.has_value(), "a broken rule does not compile");
    expect(error->line == 3, "the error is on line 3, not " + std::to_string(error->line));
    expect(error->message.find("near 'end'") != std::string::npos,
           "Lua's message without the chunk name: " + error->message);

    // Compiling does not run: an endless loop compiles and returns.
    expect(!validate::luaSyntaxError("while true do end\n"), "a loop is only compiled");
}

void apiUses()
{
    const std::string source = "-- ppuc.pulseCoil(1, 2) in a comment\n"
                               "--[[ ppuc.switchState(3)\n"
                               "]] local s = \"ppuc.setCoil(4, true)\"\n"
                               "local t = [==[ ppuc.blinkLamp(5) ]==]\n"
                               "function ppuc.onSwitchChanged(number, state)\n"
                               "  if ppuc.game then ppuc.game.addScore(100) end\n"
                               "  ppuc.pulseCoil( 17 , 30)\n"
                               "  ppuc.switchState(n)\n"
                               "end\n"
                               "ppuc.helper = function() end\n"
                               "local a = ppuc.x == 1\n";
    const std::vector<validate::LuaApiUse> uses = validate::luaApiUses(source);
    expect(uses.size() == 7, "seven uses outside comments and strings, not " +
                                 std::to_string(uses.size()));
    expect(uses[0].name == "ppuc.onSwitchChanged" && uses[0].defined && uses[0].line == 5,
           "the handler's definition on line 5");
    expect(uses[1].name == "ppuc.game" && !uses[1].called, "the table tested");
    expect(uses[2].name == "ppuc.game.addScore" && uses[2].called && uses[2].firstInteger == 100,
           "a call into ppuc.game");
    expect(uses[3].name == "ppuc.pulseCoil" && uses[3].firstInteger == 17 && uses[3].line == 7,
           "the literal coil number");
    expect(uses[4].name == "ppuc.switchState" && uses[4].called && !uses[4].firstInteger,
           "a variable is no literal");
    expect(uses[5].name == "ppuc.helper" && uses[5].defined, "an assignment defines");
    expect(uses[6].name == "ppuc.x" && !uses[6].defined, "a comparison does not define");
}

model::Game minimal()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    return std::move(*imported.game);
}

std::vector<validate::Issue> luaIssues(const model::Game& game, const std::string& id)
{
    std::vector<validate::Issue> found;
    for (const validate::Issue& issue : validate::validate(game)) {
        if (issue.componentId == id && issue.field == "lua") {
            found.push_back(issue);
        }
    }
    return found;
}

void rulesOfAGame()
{
    model::Game game = minimal();
    edit::History history;
    std::string id;
    history.apply(game, edit::addComponent(game, model::ComponentKind::Rule, {}, &id));
    expect(luaIssues(game, id).empty(), "an empty rule is not judged");

    // Switch 22 and coil 45 are the minimal game's; switch 99 and coil 98 are not.
    history.apply(game, edit::setAttachment(game, id, "lua",
                                            "function ppuc.onSwitchChanged(n, s)\n"
                                            "  if ppuc.switchState(22) then\n"
                                            "    ppuc.pulseCoil(45, 20)\n"
                                            "  end\n"
                                            "  ppuc.switchState(99)\n"
                                            "  ppuc.pulseCoil(98, 20)\n"
                                            "  ppuc.pulseColi(45, 20)\n"
                                            "  ppuc.myHelper()\n"
                                            "end\n"
                                            "function ppuc.onSwichChanged(n, s) end\n"));
    std::vector<validate::Issue> issues = luaIssues(game, id);
    std::set<std::string> messages;
    for (const validate::Issue& issue : issues) {
        expect(issue.severity == validate::Severity::Warning, "only warnings: " + issue.message);
        messages.insert(issue.message);
    }
    for (const std::string& message : {
             std::string("line 5: ppuc.switchState(99): the game has no switch 99"),
             std::string("line 6: ppuc.pulseCoil(98): the game has no coil 98"),
             std::string("line 7: ppuc has no function ppuc.pulseColi"),
             std::string("line 8: ppuc has no function ppuc.myHelper"),
             std::string("line 10: ppuc never calls ppuc.onSwichChanged"),
         }) {
        expect(messages.count(message) == 1, "the warning '" + message + "'");
    }
    expect(issues.size() == 5, "five warnings, not " + std::to_string(issues.size()));

    // A helper another rule puts on the ppuc table is there: one Lua state runs all rules.
    std::string helper;
    history.apply(game, edit::addComponent(game, model::ComponentKind::Rule, {}, &helper));
    history.apply(game, edit::setAttachment(game, helper, "lua",
                                            "function ppuc.myHelper() end\n"));
    expect(luaIssues(game, id).size() == 4, "the helper is defined in another rule");

    history.apply(game, edit::setAttachment(game, helper, "lua", "function ppuc.x(\n"));
    issues = luaIssues(game, helper);
    expect(issues.size() == 1 && issues[0].severity == validate::Severity::Error &&
               issues[0].line == 2,
           "a syntax error is an error at its line");

    // A disabled rule is not loaded by ppuc, so not judged.
    history.apply(game, edit::setField(game, helper, "enabled", value::Value::boolean(false)));
    expect(luaIssues(game, helper).empty(), "a disabled rule is not judged");
}

// The names ppuc registers, from its source: SetPpucFunction, RegisterLuaGameApi,
// RegisterLuaDmdApi and kHandlerNames.
void apiMatchesPpuc(const std::filesystem::path& ppuc)
{
    const std::optional<std::string> engine =
        io::readTextFile(ppuc / "src" / "LuaRulesEngine.cpp");
    const std::optional<std::string> gameApi = io::readTextFile(ppuc / "src" / "LuaGameApi.cpp");
    if (!engine || !gameApi) {
        std::cout << "skipped: the Lua API (no ppuc sources in " << ppuc.string() << ")\n";
        return;
    }
    std::set<std::string> registered;
    const auto collect = [&registered](const std::string& text, const std::regex& pattern,
                                       const std::string& table) {
        for (auto it = std::sregex_iterator(text.begin(), text.end(), pattern);
             it != std::sregex_iterator(); ++it) {
            registered.insert(table + "." + (*it)[1].str());
        }
    };
    collect(*engine, std::regex(R"(SetPpucFunction\(m_lua,\s*this,\s*"(\w+)\")"), "ppuc");
    const size_t handlersStart = engine->find("kHandlerNames[] = {");
    expect(handlersStart != std::string::npos, "ppuc's kHandlerNames");
    const size_t handlersEnd = engine->find("};", handlersStart);
    collect(engine->substr(handlersStart, handlersEnd - handlersStart),
            std::regex(R"re("(\w+)")re"), "ppuc");
    const size_t gameStart = gameApi->find("void RegisterLuaGameApi(");
    const size_t dmdStart = gameApi->find("void RegisterLuaDmdApi(");
    expect(gameStart != std::string::npos && dmdStart != std::string::npos,
           "ppuc's RegisterLuaGameApi and RegisterLuaDmdApi");
    const std::regex luaFunction(R"(SetLuaFunction\(L,\s*\w+,\s*"(\w+)\")");
    collect(gameApi->substr(gameStart, dmdStart - gameStart), luaFunction, "ppuc.game");
    collect(gameApi->substr(dmdStart), luaFunction, "ppuc.dmd");

    std::set<std::string> table;
    for (const model::LuaFunction& function : model::luaFunctions()) {
        table.insert(function.name);
    }
    for (const model::LuaHandler& handler : model::luaHandlers()) {
        table.insert(handler.name);
    }
    for (const std::string& name : registered) {
        expect(table.count(name) == 1,
               name + " is registered in ppuc; add it to core/model/LuaApi.cpp");
    }
    for (const std::string& name : table) {
        expect(registered.count(name) == 1,
               name + " is not registered in ppuc any more; remove it from core/model/LuaApi.cpp");
    }
}

} // namespace

void runLuaTests()
{
    syntaxCheck();
    apiUses();
    rulesOfAGame();
    apiMatchesPpuc(std::filesystem::path(PPUC_CONFIG_STACK_DIR) / "ppuc");
    std::cout << "checked: the rules' Lua and ppuc's Lua API\n";
}
