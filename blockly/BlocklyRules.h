#pragma once

#include <string>
#include <vector>

#include "model/Game.h"
#include "validate/Validation.h"

namespace ppucconfig::blockly {

// The rules made with config-tool's Blockly (editorMode "blockly", their blocks kept as the
// attachment "blockly.json"), and whether their Lua is what the blocks make (BlocklyLua). A Lua
// changed by hand since, or by a script, differs: then the Lua is made from the blocks again, or
// the rule becomes a Lua rule.
struct RuleBlocks {
    std::string ruleId;
    std::string title;
    // The Lua the blocks make, or why they make none.
    std::string generated;
    std::string error;
    bool same = false;
};

[[nodiscard]] bool isBlocklyRule(const model::Component& rule);
[[nodiscard]] std::vector<RuleBlocks> checkRules(const model::Game& game);
// What the checks say about them, for the Issues: a warning per rule whose Lua differs, an error
// per rule whose blocks make no Lua.
[[nodiscard]] std::vector<validate::Issue> issues(const model::Game& game);

} // namespace ppucconfig::blockly
