#pragma once

#include <memory>
#include <string>

namespace ppucconfig::blockly {

// A rule's blocks (config-tool's Blockly workspace, as JSON) into the rule's Lua, with Blockly's
// own Lua generator and config-tool's PPUC blocks (libs/blockly), run in Qt's JavaScript engine.
// The engine is made on the first use and kept; one thread only.
class BlocklyLua {
public:
    BlocklyLua();
    ~BlocklyLua();
    BlocklyLua(const BlocklyLua&) = delete;
    BlocklyLua& operator=(const BlocklyLua&) = delete;

    struct Result {
        bool ok = false;
        std::string lua;
        std::string error;
    };
    [[nodiscard]] Result generate(const std::string& blocksJson);

    // The one the program uses.
    static BlocklyLua& shared();

private:
    struct Engine;
    std::unique_ptr<Engine> m_engine;
    std::string m_loadError;
    bool m_loaded = false;
    void load();
};

} // namespace ppucconfig::blockly
