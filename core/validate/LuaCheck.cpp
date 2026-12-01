#include "validate/LuaCheck.h"

#include <cctype>
#include <memory>

#include <lua.hpp>

namespace ppucconfig::validate {

namespace {

constexpr const char* kChunkName = "=rule";

struct LuaStateDeleter {
    void operator()(lua_State* state) const { lua_close(state); }
};

bool isNameStart(char c)
{
    return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool isNameChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// Reads Lua's tokens far enough to find dotted names outside comments and strings.
class Scanner {
public:
    explicit Scanner(std::string_view source)
        : m_source(source)
    {
    }

    std::vector<LuaApiUse> run()
    {
        std::string previousWord;
        while (m_pos < m_source.size()) {
            const char c = m_source[m_pos];
            if (c == '\n') {
                ++m_line;
                ++m_pos;
            } else if (c == '-' && peek(1) == '-') {
                m_pos += 2;
                if (!skipLongBracket()) {
                    while (m_pos < m_source.size() && m_source[m_pos] != '\n') {
                        ++m_pos;
                    }
                }
            } else if (c == '"' || c == '\'') {
                skipQuoted(c);
                previousWord.clear();
            } else if (c == '[' && (peek(1) == '[' || peek(1) == '=')) {
                if (!skipLongBracket()) {
                    ++m_pos;
                }
                previousWord.clear();
            } else if (isNameStart(c)) {
                const int line = m_line;
                std::string name = readName();
                // A dotted name: ppuc.game.addScore (not ppuc:method, not a..b).
                while (peek(0) == '.' && peek(1) != '.' && isNameStart(peek(1))) {
                    ++m_pos;
                    name += '.';
                    name += readName();
                }
                if (name == "ppuc" || name.rfind("ppuc.", 0) == 0) {
                    m_uses.push_back(use(line, name, previousWord == "function"));
                }
                previousWord = name;
            } else {
                if (!std::isspace(static_cast<unsigned char>(c))) {
                    previousWord.clear();
                }
                ++m_pos;
            }
        }
        return std::move(m_uses);
    }

private:
    [[nodiscard]] char peek(size_t offset) const
    {
        return m_pos + offset < m_source.size() ? m_source[m_pos + offset] : '\0';
    }

    std::string readName()
    {
        const size_t start = m_pos;
        while (m_pos < m_source.size() && isNameChar(m_source[m_pos])) {
            ++m_pos;
        }
        return std::string(m_source.substr(start, m_pos - start));
    }

    // At "[" of [[ or [==[: skips to the matching close; false when it is no long bracket.
    bool skipLongBracket()
    {
        if (peek(0) != '[') {
            return false;
        }
        size_t level = 0;
        while (peek(1 + level) == '=') {
            ++level;
        }
        if (peek(1 + level) != '[') {
            return false;
        }
        m_pos += level + 2;
        const std::string close = "]" + std::string(level, '=') + "]";
        while (m_pos < m_source.size()) {
            if (m_source.compare(m_pos, close.size(), close) == 0) {
                m_pos += close.size();
                return true;
            }
            if (m_source[m_pos] == '\n') {
                ++m_line;
            }
            ++m_pos;
        }
        return true;
    }

    void skipQuoted(char quote)
    {
        ++m_pos;
        while (m_pos < m_source.size()) {
            const char c = m_source[m_pos];
            if (c == '\\') {
                if (peek(1) == '\n') {
                    ++m_line;
                }
                m_pos += 2;
                continue;
            }
            ++m_pos;
            if (c == quote || c == '\n') {
                if (c == '\n') {
                    ++m_line;
                }
                return;
            }
        }
    }

    void skipBlanks()
    {
        while (m_pos < m_source.size() &&
               (m_source[m_pos] == ' ' || m_source[m_pos] == '\t' || m_source[m_pos] == '\r')) {
            ++m_pos;
        }
    }

    // What follows the name: a call, an assignment, a first integer argument. Looks ahead
    // only, so the scan goes on right after the name.
    LuaApiUse use(int line, const std::string& name, bool afterFunction)
    {
        LuaApiUse result;
        result.line = line;
        result.name = name;
        result.defined = afterFunction;
        const size_t saved = m_pos;
        skipBlanks();
        if (!afterFunction && peek(0) == '=' && peek(1) != '=') {
            result.defined = true;
        } else if (!afterFunction && peek(0) == '(') {
            result.called = true;
            ++m_pos;
            skipBlanks();
            bool negative = false;
            if (peek(0) == '-') {
                negative = true;
                ++m_pos;
            }
            const size_t digits = m_pos;
            while (std::isdigit(static_cast<unsigned char>(peek(0))) != 0) {
                ++m_pos;
            }
            if (m_pos > digits && m_pos - digits <= 9) {
                const std::string text(m_source.substr(digits, m_pos - digits));
                skipBlanks();
                if (peek(0) == ',' || peek(0) == ')') {
                    const int64_t number = std::stoll(text);
                    result.firstInteger = negative ? -number : number;
                }
            }
        }
        m_pos = saved;
        return result;
    }

    std::string_view m_source;
    size_t m_pos = 0;
    int m_line = 1;
    std::vector<LuaApiUse> m_uses;
};

} // namespace

std::optional<LuaSyntaxError> luaSyntaxError(std::string_view source)
{
    const std::unique_ptr<lua_State, LuaStateDeleter> state(luaL_newstate());
    if (!state) {
        return LuaSyntaxError{0, "Lua could not start"};
    }
    // "t": text only. Compiling does not run anything of the chunk.
    if (luaL_loadbufferx(state.get(), source.data(), source.size(), kChunkName, "t") == LUA_OK) {
        return std::nullopt;
    }
    const char* raw = lua_tostring(state.get(), -1);
    std::string message = raw ? raw : "syntax error";
    LuaSyntaxError error;
    // "rule:12: unexpected symbol near 'x'"
    const std::string prefix = std::string(kChunkName + 1) + ":";
    if (message.rfind(prefix, 0) == 0) {
        size_t pos = prefix.size();
        int line = 0;
        while (pos < message.size() && std::isdigit(static_cast<unsigned char>(message[pos]))) {
            line = line * 10 + (message[pos] - '0');
            ++pos;
        }
        if (pos < message.size() && message[pos] == ':') {
            error.line = line;
            message = message.substr(pos + 1);
            if (!message.empty() && message.front() == ' ') {
                message.erase(0, 1);
            }
        }
    }
    error.message = message;
    return error;
}

std::vector<LuaApiUse> luaApiUses(std::string_view source)
{
    return Scanner(source).run();
}

} // namespace ppucconfig::validate
