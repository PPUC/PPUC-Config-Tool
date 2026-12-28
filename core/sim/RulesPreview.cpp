#include "sim/RulesPreview.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <system_error>

#include <lua.hpp>

#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "lsp/LuaWorkspace.h"
#include "model/Lamps.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"
#include "value/Value.h"

namespace ppucconfig::sim {

using model::Component;
using model::ComponentKind;
using value::Value;

extern const char* const kSimulatorLua;
extern const char* const kPreviewLua;

namespace {

using Clock = std::chrono::steady_clock;

// What the rules may use up: a rule that never ends must not stop the window, nor one that
// collects without end take the computer's memory.
constexpr std::size_t kMemoryLimit = std::size_t{256} * 1024 * 1024;
constexpr std::chrono::milliseconds kLoadTime{5000};
constexpr std::chrono::milliseconds kCallTime{1000};
constexpr int kHookInstructions = 10000;

bool endsWithLua(const std::string& path)
{
    return path.size() > 4 && path.compare(path.size() - 4, 4, ".lua") == 0;
}

// A Lua value as a Value: a table with only 1..n is a list. Deep enough for what the Lua side
// hands over; it makes no cycles.
Value toValue(lua_State* L, int index, int depth = 0)
{
    index = lua_absindex(L, index);
    switch (lua_type(L, index)) {
    case LUA_TBOOLEAN:
        return Value::boolean(lua_toboolean(L, index) != 0);
    case LUA_TNUMBER:
        if (lua_isinteger(L, index)) {
            return Value::integer(lua_tointeger(L, index));
        }
        return Value::integer(static_cast<int64_t>(lua_tonumber(L, index)));
    case LUA_TSTRING: {
        std::size_t size = 0;
        const char* text = lua_tolstring(L, index, &size);
        return Value::string(std::string(text, size));
    }
    case LUA_TTABLE:
        break;
    default:
        return {};
    }
    if (depth > 6 || !lua_checkstack(L, 4)) {
        return {};
    }
    const lua_Unsigned count = lua_rawlen(L, index);
    if (count > 0) {
        Value list = Value::list();
        for (lua_Unsigned i = 1; i <= count; ++i) {
            lua_rawgeti(L, index, static_cast<lua_Integer>(i));
            list.push(toValue(L, -1, depth + 1));
            lua_pop(L, 1);
        }
        return list;
    }
    Value map = Value::map();
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING) {
            map.set(lua_tostring(L, -2), toValue(L, -1, depth + 1));
        }
        lua_pop(L, 1);
    }
    return map;
}

std::string textAt(const Value& map, const char* key)
{
    const Value* value = map.find(key);
    return value && value->isScalar() ? value->text() : std::string();
}

int64_t integerAt(const Value& map, const char* key)
{
    const Value* value = map.find(key);
    return value ? value->toInteger().value_or(0) : 0;
}

bool flagAt(const Value& map, const char* key)
{
    const Value* value = map.find(key);
    return value && value->toBool().value_or(false);
}

std::vector<std::string> textsAt(const Value& map, const char* key)
{
    std::vector<std::string> out;
    if (const Value* list = map.find(key); list && list->isList()) {
        for (const Value& item : list->items()) {
            out.push_back(item.text());
        }
    }
    return out;
}

std::vector<int> numbersAt(const Value& map, const char* key)
{
    std::vector<int> out;
    if (const Value* list = map.find(key); list && list->isList()) {
        for (const Value& item : list->items()) {
            if (const std::optional<int64_t> number = item.toInteger()) {
                out.push_back(static_cast<int>(*number));
            }
        }
    }
    return out;
}

// "RRGGBB" of a color as rules write it; empty for anything else.
std::string colorOf(std::string text)
{
    if (!text.empty() && text.front() == '#') {
        text.erase(0, 1);
    }
    const bool hex = text.size() == 6 && std::all_of(text.begin(), text.end(), [](char c) {
        return std::isxdigit(static_cast<unsigned char>(c)) != 0;
    });
    return hex ? text : std::string();
}

int where(lua_State* L)
{
    luaL_where(L, static_cast<int>(luaL_checkinteger(L, 1)));
    return 1;
}

} // namespace

struct RulesPreview::Host {
    lua_State* L = nullptr;
    std::size_t memory = 0;
    Clock::time_point deadline;

    ~Host()
    {
        if (L) {
            lua_close(L);
        }
    }

    static void* allocate(void* data, void* block, std::size_t oldSize, std::size_t newSize)
    {
        auto* host = static_cast<Host*>(data);
        if (!block) {
            oldSize = 0;
        }
        if (newSize == 0) {
            std::free(block);
            host->memory -= oldSize;
            return nullptr;
        }
        if (newSize > oldSize && host->memory + (newSize - oldSize) > kMemoryLimit) {
            return nullptr;
        }
        void* moved = std::realloc(block, newSize);
        if (moved) {
            host->memory = host->memory - oldSize + newSize;
        }
        return moved;
    }

    static Host* of(lua_State* L)
    {
        void* data = nullptr;
        lua_getallocf(L, &data);
        return static_cast<Host*>(data);
    }

    static void hook(lua_State* L, lua_Debug*)
    {
        if (Clock::now() >= of(L)->deadline) {
            // From here on every instruction fails, so that a rule's own pcall ends too.
            lua_sethook(L, &Host::hook, LUA_MASKCOUNT, 1);
            luaL_error(L, "the rules did not come to an end");
        }
    }

    void allow(std::chrono::milliseconds time)
    {
        deadline = Clock::now() + time;
        lua_sethook(L, &Host::hook, LUA_MASKCOUNT, kHookInstructions);
    }
};

std::vector<RulesFile> rulesFiles(const model::Game& resolved,
                                  const std::filesystem::path& kitFolder)
{
    std::vector<RulesFile> files;
    auto sortFrom = [&files](std::size_t first) {
        std::sort(files.begin() + static_cast<std::ptrdiff_t>(first), files.end(),
                  [](const RulesFile& a, const RulesFile& b) { return a.name < b.name; });
    };
    std::error_code code;
    if (lsp::usesKit(resolved) && !kitFolder.empty() &&
        std::filesystem::is_directory(kitFolder, code)) {
        for (const auto& entry : std::filesystem::directory_iterator(kitFolder, code)) {
            const std::string name = io::utf8FromPath(entry.path().filename());
            if (entry.is_regular_file(code) && endsWithLua(name)) {
                if (std::optional<std::string> text = io::readTextFile(entry.path())) {
                    files.push_back({name, std::move(*text), {}, true});
                }
            }
        }
        sortFrom(0);
        const Value* gameYaml = resolved.game().fields.find(runtime::kGameGameYaml);
        const Value* addons = gameYaml ? gameYaml->find("kitAddons") : nullptr;
        for (const Value& addon : addons && addons->isList() ? addons->items()
                                                             : std::vector<Value>()) {
            const std::size_t first = files.size();
            const std::string folder = "addons/" + addon.text() + "/";
            for (const model::Asset& asset : resolved.assets()) {
                if (asset.path.rfind(folder, 0) == 0 && endsWithLua(asset.path) &&
                    asset.path.find('/', folder.size()) == std::string::npos) {
                    if (std::optional<std::string> text = project::readAsset(asset)) {
                        files.push_back(
                            {asset.path.substr(folder.size()), std::move(*text), {}, true});
                    }
                }
            }
            sortFrom(first);
        }
    }
    const std::size_t first = files.size();
    for (const Component* rule : resolved.ofKind(ComponentKind::Rule)) {
        const auto lua = rule->attachments.find("lua");
        if (lua != rule->attachments.end()) {
            files.push_back({runtime::ruleFileName(*rule), lua->second, rule->id, false});
        }
    }
    sortFrom(first);
    return files;
}

RulesPreview::RulesPreview(std::vector<RulesFile> files, const model::Game& resolved,
                           const std::string& language)
    : m_host(std::make_unique<Host>())
    , m_files(std::move(files))
{
    m_host->L = lua_newstate(&Host::allocate, m_host.get(), 0);
    lua_State* L = m_host->L;
    if (!L) {
        note("no memory for Lua");
        return;
    }
    // What ppuc opens. The rules see them through the simulator's sandbox.
    for (const luaL_Reg& library : {luaL_Reg{LUA_GNAME, luaopen_base},
                                    luaL_Reg{LUA_TABLIBNAME, luaopen_table},
                                    luaL_Reg{LUA_STRLIBNAME, luaopen_string},
                                    luaL_Reg{LUA_MATHLIBNAME, luaopen_math}}) {
        luaL_requiref(L, library.name, library.func, 1);
        lua_pop(L, 1);
    }
    m_host->allow(kLoadTime);
    auto failed = [&](int status) {
        if (status != LUA_OK) {
            const char* message = lua_tostring(L, -1);
            note(message ? message : "an error without a message");
            lua_settop(L, 0);
        }
        return status != LUA_OK;
    };
    if (failed(luaL_loadstring(L, kPreviewLua)) || failed(luaL_loadstring(L, kSimulatorLua)) ||
        failed(lua_pcall(L, 0, 1, 0))) {
        return;
    }
    lua_createtable(L, static_cast<int>(m_files.size()), 0);
    for (std::size_t i = 0; i < m_files.size(); ++i) {
        lua_createtable(L, 0, 3);
        lua_pushlstring(L, m_files[i].name.data(), m_files[i].name.size());
        lua_setfield(L, -2, "name");
        lua_pushlstring(L, m_files[i].text.data(), m_files[i].text.size());
        lua_setfield(L, -2, "text");
        lua_pushboolean(L, m_files[i].kit ? 1 : 0);
        lua_setfield(L, -2, "kit");
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    lua_createtable(L, 0, 2);
    lua_pushlstring(L, language.data(), language.size());
    lua_setfield(L, -2, "language");
    lua_newtable(L);
    lua_Integer coils = 0;
    for (const Component* output : resolved.ofKind(ComponentKind::Output)) {
        if (model::isGiOutput(*output)) {
            continue;
        }
        lua_pushinteger(L, model::intField(output->fields, "number"));
        lua_rawseti(L, -2, ++coils);
    }
    lua_setfield(L, -2, "coils");
    lua_pushcfunction(L, &where);
    if (failed(lua_pcall(L, 4, 1, 0))) {
        return;
    }
    lua_setfield(L, LUA_REGISTRYINDEX, "ppuc.preview");

    if (!call("describe")) {
        return;
    }
    const Value description = toValue(L, -1);
    lua_settop(L, 0);
    m_usesKit = flagAt(description, "usesKit");
    if (const Value* modes = description.find("modes"); modes && modes->isList()) {
        for (const Value& entry : modes->items()) {
            RulesMode mode;
            mode.name = textAt(entry, "name");
            mode.title = textAt(entry, "title");
            mode.text = textAt(entry, "text");
            mode.group = textAt(entry, "group");
            mode.priority = integerAt(entry, "priority");
            for (const std::string& color : textsAt(entry, "colors")) {
                if (const std::string hex = colorOf(color); !hex.empty()) {
                    mode.colors.push_back(hex);
                }
            }
            mode.shots = textsAt(entry, "shots");
            mode.switches = numbersAt(entry, "switches");
            mode.persistent = flagAt(entry, "persistent");
            mode.mustComplete = flagAt(entry, "mustComplete");
            if (const Value* config = entry.find("config"); config && config->isList()) {
                for (const Value& setting : config->items()) {
                    mode.config.emplace_back(textAt(setting, "key"), textAt(setting, "value"));
                }
            }
            mode.place = placeOf(textAt(entry, "at"));
            m_modes.push_back(std::move(mode));
        }
    }
    if (const Value* shots = description.find("shots"); shots && shots->isList()) {
        for (const Value& entry : shots->items()) {
            m_shots.push_back({textAt(entry, "name"), textAt(entry, "group"),
                               numbersAt(entry, "switches"), numbersAt(entry, "after"),
                               numbersAt(entry, "lamps"), placeOf(textAt(entry, "at"))});
        }
    }
    (void)snapshot();
}

RulesPreview::~RulesPreview() = default;

const RulesMode* RulesPreview::mode(const std::string& name) const
{
    const auto it = std::find_if(m_modes.begin(), m_modes.end(),
                                 [&](const RulesMode& mode) { return mode.name == name; });
    return it == m_modes.end() ? nullptr : &*it;
}

const RulesShot* RulesPreview::shot(const std::string& name) const
{
    const auto it = std::find_if(m_shots.begin(), m_shots.end(),
                                 [&](const RulesShot& shot) { return shot.name == name; });
    return it == m_shots.end() ? nullptr : &*it;
}

void RulesPreview::note(const std::string& problem)
{
    if (std::find(m_problems.begin(), m_problems.end(), problem) == m_problems.end()) {
        m_problems.push_back(problem);
    }
}

bool RulesPreview::call(const char* function, const std::string* text, const int64_t* number)
{
    lua_State* L = m_host->L;
    if (!L) {
        return false;
    }
    lua_settop(L, 0);
    if (lua_getfield(L, LUA_REGISTRYINDEX, "ppuc.preview") != LUA_TTABLE) {
        lua_settop(L, 0);
        return false;
    }
    lua_getfield(L, -1, function);
    lua_remove(L, -2);
    int arguments = 0;
    if (text) {
        lua_pushlstring(L, text->data(), text->size());
        ++arguments;
    }
    if (number) {
        lua_pushinteger(L, *number);
        ++arguments;
    }
    m_host->allow(kCallTime);
    if (lua_pcall(L, arguments, 1, 0) != LUA_OK) {
        const char* message = lua_tostring(L, -1);
        note(message ? message : "an error without a message");
        lua_settop(L, 0);
        return false;
    }
    return true;
}

void RulesPreview::startAttract()
{
    call("startAttract");
}

void RulesPreview::startGame()
{
    call("startGame");
}

bool RulesPreview::startMode(const std::string& name)
{
    return call("startMode", &name) && lua_toboolean(m_host->L, -1) != 0;
}

bool RulesPreview::running(const std::string& name)
{
    return call("running", &name) && lua_toboolean(m_host->L, -1) != 0;
}

void RulesPreview::advance(int64_t milliseconds)
{
    call("advance", nullptr, &milliseconds);
}

RulesSnapshot RulesPreview::snapshot(const std::string& mode)
{
    RulesSnapshot out;
    if (!call("snapshot", mode.empty() ? nullptr : &mode)) {
        return out;
    }
    const Value now = toValue(m_host->L, -1);
    lua_settop(m_host->L, 0);
    out.now = integerAt(now, "now");
    out.score = integerAt(now, "score");
    out.inGame = flagAt(now, "inGame");
    out.running = textsAt(now, "running");
    for (const std::string& problem : textsAt(now, "problems")) {
        note(problem);
    }
    if (const Value* lamps = now.find("lamps"); lamps && lamps->isList()) {
        for (const Value& lamp : lamps->items()) {
            out.lamps.push_back({static_cast<int>(integerAt(lamp, "number")),
                                 colorOf(textAt(lamp, "color")),
                                 static_cast<int>(integerAt(lamp, "on")),
                                 static_cast<int>(integerAt(lamp, "off")), flagAt(lamp, "own")});
        }
    }
    return out;
}

RulesPlace RulesPreview::placeOf(const std::string& message) const
{
    for (const RulesFile& file : m_files) {
        if (message.compare(0, file.name.size() + 1, file.name + ":") == 0) {
            return {file.ruleId, file.name, std::atoi(message.c_str() + file.name.size() + 1)};
        }
    }
    return {};
}

} // namespace ppucconfig::sim
