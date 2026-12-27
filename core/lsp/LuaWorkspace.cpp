#include "lsp/LuaWorkspace.h"

#include <algorithm>
#include <cctype>
#include <set>

#include "io/Json.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/LuaApi.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

namespace ppucconfig::lsp {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

constexpr const char* kDefinitionsFile = "library/ppuc.lua";
constexpr const char* kSettingsFile = ".luarc.json";

bool isName(const std::string& text)
{
    if (text.empty() || std::isdigit(static_cast<unsigned char>(text.front()))) {
        return false;
    }
    return std::all_of(text.begin(), text.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    });
}

struct Parameter {
    std::string name;
    bool optional = false;
    std::string type = "any";
};

bool isKeyword(const std::string& name)
{
    const std::vector<std::string>& keywords = model::luaKeywords();
    return std::find(keywords.begin(), keywords.end(), name) != keywords.end();
}

// "name [, durationMs]" -> name, durationMs?; "windowMs, id1, id2, ..." -> windowMs, id1, id2,
// ...; what is no name is left out.
std::vector<Parameter> parameters(const std::string& text)
{
    std::vector<Parameter> out;
    bool optional = false;
    std::string word;
    auto flush = [&] {
        std::string name;
        for (const char c : word) {
            if (!std::isspace(static_cast<unsigned char>(c))) {
                name += c;
            }
        }
        if (name == "...") {
            out.push_back({name, true});
        } else if (name == "function") {
            // The API's "delayMs, function": a callback, under a name Lua allows.
            out.push_back({"fn", optional, "function"});
        } else if (isName(name)) {
            out.push_back({isKeyword(name) ? name + "_" : name, optional});
        }
        word.clear();
    };
    for (const char c : text) {
        if (c == '[') {
            flush();
            optional = true;
        } else if (c == ']') {
            flush();
        } else if (c == ',') {
            flush();
        } else {
            word += c;
        }
    }
    flush();
    // Once one is optional, the rest are too.
    for (std::size_t i = 1; i < out.size(); ++i) {
        out[i].optional = out[i].optional || out[i - 1].optional;
    }
    return out;
}

std::string declaration(const std::string& name, const std::string& parameterText,
                        const std::string& description, bool query)
{
    std::string text;
    if (!description.empty()) {
        text += "---" + description + "\n";
    }
    std::string list;
    for (const Parameter& parameter : parameters(parameterText)) {
        if (parameter.name == "...") {
            text += "---@param ... any\n";
        } else {
            text += "---@param " + parameter.name + (parameter.optional ? "?" : "") + " " +
                    parameter.type + "\n";
        }
        list += (list.empty() ? "" : ", ") + parameter.name;
    }
    if (query) {
        text += "---@return boolean\n";
    }
    return text + "function " + name + "(" + list + ") end\n\n";
}

// The variant whose rules the workspace holds.
std::string variantOf(const Game& game, const std::string& ruleId)
{
    if (const Component* rule = game.find(ruleId)) {
        if (const Value* variants = rule->fields.find("variants");
            variants && variants->isList() && !variants->items().empty()) {
            return variants->items().front().text();
        }
    }
    const Component* fallback = runtime::defaultVariant(game);
    return fallback ? fallback->id : std::string();
}


} // namespace

bool usesKit(const Game& resolved)
{
    const Value* gameYaml = resolved.game().fields.find(runtime::kGameGameYaml);
    const Value* kit = gameYaml ? gameYaml->find("kit") : nullptr;
    return kit && kit->isScalar() && (kit->text() == "true" || kit->text() == "1");
}

std::string ppucDefinitions()
{
    std::string text =
        "---@meta\n"
        "-- ppuc's Lua API, as the config tool knows it (model/LuaApi). Written by the tool for\n"
        "-- lua-language-server; do not edit.\n\n"
        "---@class ppuc\nppuc = {}\n---@class ppuc.game\nppuc.game = {}\n"
        "---@class ppuc.dmd\nppuc.dmd = {}\n\n";
    for (const model::LuaFunction& function : model::luaFunctions()) {
        text += declaration(function.name, function.parameters, function.description, false);
    }
    text += "-- The handlers ppuc calls when a rule defines them.\n\n";
    for (const model::LuaHandler& handler : model::luaHandlers()) {
        text += declaration(handler.name, handler.parameters, handler.description, handler.query);
    }
    return text;
}

Workspace luaWorkspace(const Game& game, const std::string& ruleId,
                       const std::filesystem::path& kitFolder)
{
    Workspace workspace;
    workspace.variantId = variantOf(game, ruleId);
    const Game resolved = runtime::variants(game).empty()
                              ? game
                              : runtime::resolveVariant(game, workspace.variantId);
    std::set<std::string> names;
    for (const Component* rule : resolved.ofKind(ComponentKind::Rule)) {
        std::string name = runtime::ruleFileName(*rule);
        if (!names.insert(name).second) {
            continue;
        }
        const auto lua = rule->attachments.find("lua");
        workspace.files.push_back({std::string(runtime::kRulesFolder) + "/" + name,
                                   lua == rule->attachments.end() ? std::string() : lua->second,
                                   rule->id});
    }
    // The rule shown is in it even when it does not run in the variant (disabled, or a game rule
    // without a custom game).
    if (game.find(ruleId) && fileOfRule(workspace, ruleId).empty()) {
        const Component* rule = game.find(ruleId);
        const auto lua = rule->attachments.find("lua");
        workspace.files.push_back({std::string(runtime::kRulesFolder) + "/" +
                                       runtime::ruleFileName(*rule),
                                   lua == rule->attachments.end() ? std::string() : lua->second,
                                   rule->id});
    }
    workspace.files.push_back({kDefinitionsFile, ppucDefinitions(), {}});
    // The kit add-ons the variant names, as its game folder carries them (addons/<name>/).
    for (const model::Asset& asset : resolved.assets()) {
        if (asset.path.rfind("addons/", 0) == 0 && asset.path.size() > 4 &&
            asset.path.compare(asset.path.size() - 4, 4, ".lua") == 0) {
            if (std::optional<std::string> text = project::readAsset(asset)) {
                workspace.files.push_back({asset.path, std::move(*text), {}});
            }
        }
    }

    Value settings = Value::map();
    settings.set("runtime.version", Value::string("Lua 5.4"));
    Value library = Value::list();
    library.push(Value::string("library"));
    std::error_code code;
    if (usesKit(resolved) && !kitFolder.empty() && std::filesystem::is_directory(kitFolder, code)) {
        library.push(Value::string(
            io::utf8FromPath(std::filesystem::weakly_canonical(kitFolder, code))));
    }
    settings.set("workspace.library", std::move(library));
    settings.set("workspace.checkThirdParty", Value::boolean(false));
    // ppuc opens base, table, string and math; the rules call each other's globals.
    settings.set("runtime.builtin", [] {
        Value builtin = Value::map();
        for (const char* closed : {"io", "os", "debug", "package", "coroutine", "utf8"}) {
            builtin.set(closed, Value::string("disable"));
        }
        return builtin;
    }());
    settings.set("diagnostics.disable", [] {
        Value disabled = Value::list();
        disabled.push(Value::string("lowercase-global"));
        return disabled;
    }());
    workspace.files.push_back({kSettingsFile, io::writeJson(settings), {}});
    return workspace;
}

std::vector<std::string> writeWorkspace(const Workspace& workspace,
                                        const std::filesystem::path& folder)
{
    std::vector<std::string> changed;
    std::set<std::string> written;
    for (const WorkspaceFile& file : workspace.files) {
        written.insert(file.path);
        const std::filesystem::path target = folder / io::pathFromUtf8(file.path);
        if (const std::optional<std::string> old = io::readTextFile(target); old && *old == file.text) {
            continue;
        }
        std::error_code code;
        std::filesystem::create_directories(target.parent_path(), code);
        if (io::writeTextFile(target, file.text)) {
            changed.push_back(file.path);
        }
    }
    // A rule the workspace no longer has: renamed, removed, or of another variant now.
    const std::filesystem::path rules = folder / runtime::kRulesFolder;
    std::error_code code;
    if (std::filesystem::is_directory(rules, code)) {
        for (const auto& entry : std::filesystem::directory_iterator(rules, code)) {
            const std::string path = std::string(runtime::kRulesFolder) + "/" +
                                     io::utf8FromPath(entry.path().filename());
            if (entry.is_regular_file() && !written.count(path)) {
                std::filesystem::remove(entry.path(), code);
                changed.push_back(path);
            }
        }
    }
    // A kit add-on file the variant no longer carries.
    const std::filesystem::path addons = folder / "addons";
    if (std::filesystem::is_directory(addons, code)) {
        std::vector<std::filesystem::path> stale;
        for (auto it = std::filesystem::recursive_directory_iterator(addons, code);
             !code && it != std::filesystem::recursive_directory_iterator(); it.increment(code)) {
            std::string path = io::utf8FromPath(std::filesystem::relative(it->path(), folder, code));
            std::replace(path.begin(), path.end(), '\\', '/');
            if (it->is_regular_file() && !written.count(path)) {
                stale.push_back(it->path());
                changed.push_back(path);
            }
        }
        for (const std::filesystem::path& file : stale) {
            std::filesystem::remove(file, code);
        }
    }
    return changed;
}

std::string ruleOfFile(const Workspace& workspace, const std::string& path)
{
    for (const WorkspaceFile& file : workspace.files) {
        if (file.path == path) {
            return file.ruleId;
        }
    }
    return {};
}

std::string fileOfRule(const Workspace& workspace, const std::string& ruleId)
{
    for (const WorkspaceFile& file : workspace.files) {
        if (!ruleId.empty() && file.ruleId == ruleId) {
            return file.path;
        }
    }
    return {};
}

} // namespace ppucconfig::lsp
