#include "BlocklyRules.h"

#include <map>

#include "BlocklyLua.h"
#include "model/Schema.h"
#include "text/Message.h"

namespace ppucconfig::blockly {

using model::Component;
using model::ComponentKind;

namespace {

// The Lua of blocks already made, by their JSON: the check runs on every edit.
const BlocklyLua::Result& generated(const std::string& json)
{
    static std::map<std::string, BlocklyLua::Result> made;
    auto it = made.find(json);
    if (it == made.end()) {
        if (made.size() > 200) {
            made.clear();
        }
        it = made.emplace(json, BlocklyLua::shared().generate(json)).first;
    }
    return it->second;
}

} // namespace

bool isBlocklyRule(const Component& rule)
{
    return rule.kind == ComponentKind::Rule &&
           model::textField(rule.fields, "editorMode") == "blockly" &&
           rule.attachments.count("blockly.json") > 0;
}

std::vector<RuleBlocks> checkRules(const model::Game& game)
{
    std::vector<RuleBlocks> rules;
    for (const Component* rule : game.ofKind(ComponentKind::Rule)) {
        if (!isBlocklyRule(*rule)) {
            continue;
        }
        RuleBlocks entry;
        entry.ruleId = rule->id;
        entry.title = model::textField(rule->fields, "title");
        const BlocklyLua::Result& made = generated(rule->attachments.at("blockly.json"));
        if (made.ok) {
            entry.generated = made.lua;
            const auto lua = rule->attachments.find("lua");
            entry.same = lua != rule->attachments.end() && lua->second == made.lua;
        } else {
            entry.error = made.error;
        }
        rules.push_back(std::move(entry));
    }
    return rules;
}

std::vector<validate::Issue> issues(const model::Game& game)
{
    std::vector<validate::Issue> found;
    for (const RuleBlocks& rule : checkRules(game)) {
        if (rule.same) {
            continue;
        }
        text::Message message =
            rule.error.empty()
                ? text::message(QT_TRANSLATE_NOOP(
                      "ppucconfig::core",
                      "The rule's Lua is not what its Blockly blocks make (changed by hand or by "
                      "a script): make the Lua from the blocks again, or make it a Lua rule, on "
                      "the rule's page"))
                : text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                  "The rule's Blockly blocks make no Lua: %1"),
                                rule.error);
        found.push_back({rule.error.empty() ? validate::Severity::Warning
                                            : validate::Severity::Error,
                         rule.ruleId, "lua", text::render(message), 0, std::move(message)});
    }
    return found;
}

} // namespace ppucconfig::blockly
