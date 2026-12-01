#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ppucconfig::model {

// What a rule can call and what ppuc calls in a rule: ppuc's Lua API, for the rules editor's
// completion and hints and for the checks. The names are ppuc's registrations
// (SetPpucFunction in src/LuaRulesEngine.cpp, RegisterLuaGameApi and RegisterLuaDmdApi in
// src/LuaGameApi.cpp, kHandlerNames); the parameters and descriptions follow
// docs/RULES_AND_EFFECTS.md and docs/EM_GAMES.md. A test compares the names with ../ppuc.

// What the first argument of a function is, where it is a device number the game must have.
enum class LuaArgument {
    None,
    Switch,
    Coil,
    Lamp,
};

struct LuaFunction {
    // With its table: "ppuc.pulseCoil", "ppuc.game.addScore".
    std::string name;
    // As the documentation writes them: "number, durationMs".
    std::string parameters;
    std::string description;
    LuaArgument first = LuaArgument::None;
    // ppuc.game.* and ppuc.dmd.*: only under engine: script.
    bool scriptEngineOnly = false;
};

struct LuaHandler {
    // "ppuc.onSwitchChanged"
    std::string name;
    std::string parameters;
    std::string description;
    // canStartGame, canAddPlayer: return a boolean.
    bool query = false;
};

[[nodiscard]] const std::vector<LuaFunction>& luaFunctions();
[[nodiscard]] const std::vector<LuaHandler>& luaHandlers();
// By the full name; nullptr when ppuc has none of that name.
[[nodiscard]] const LuaFunction* findLuaFunction(std::string_view name);
[[nodiscard]] const LuaHandler* findLuaHandler(std::string_view name);
// The tables a name may start with: "ppuc", "ppuc.game", "ppuc.dmd".
[[nodiscard]] bool isLuaApiTable(std::string_view name);
// "function ppuc.onSwitchChanged(number, state)\n  \nend\n"; a query handler returns true.
[[nodiscard]] std::string handlerTemplate(const LuaHandler& handler);

// Lua's reserved words, and the standard library ppuc opens (base, table, string, math).
[[nodiscard]] const std::vector<std::string>& luaKeywords();
[[nodiscard]] const std::vector<std::string>& luaLibraryNames();

} // namespace ppucconfig::model
