#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ppucconfig::validate {

// A rule's Lua, looked at without running it: compiled with the Lua ppuc runs (5.5), and read
// for the names of ppuc's API it uses.

struct LuaSyntaxError {
    // 1-based; 0 when Lua named none.
    int line = 0;
    // Lua's message without the chunk name and line: "unexpected symbol near 'x'".
    std::string message;
};

// Compiles the chunk; nothing when it compiles.
[[nodiscard]] std::optional<LuaSyntaxError> luaSyntaxError(std::string_view source);

// A dotted name starting with "ppuc", where the rule uses or defines it.
struct LuaApiUse {
    int line = 1;
    // "ppuc.pulseCoil", "ppuc.game.addScore", "ppuc.onSwitchChanged".
    std::string name;
    // `function ppuc.x(...)` or `ppuc.x = ...`.
    bool defined = false;
    // A call: `ppuc.x(`.
    bool called = false;
    // The call's first argument when it is an integer literal: ppuc.pulseCoil(17, 30).
    std::optional<int64_t> firstInteger;
};

// Every use, in the order of the source; comments and strings are skipped.
[[nodiscard]] std::vector<LuaApiUse> luaApiUses(std::string_view source);

} // namespace ppucconfig::validate
