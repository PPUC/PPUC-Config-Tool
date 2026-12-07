#include "BlocklyLua.h"

#include <QCoreApplication>
#include <QFile>
#include <QLoggingCategory>
#include <QJSEngine>
#include <QJSValue>

namespace ppucconfig::blockly {

namespace {

// What Blockly expects of a browser, as far as making Lua needs it: a window, a document that
// makes the few XML elements a block's state is kept in, and timers it may ask for (events are
// off while generating).
const char* kPrelude = R"JS(
var globalThis = this; var window = this; var self = this;
function __Element(ns, name) {
  this.namespaceURI = ns; this.nodeName = this.tagName = name;
  this.attributes = {}; this.childNodes = [];
}
__Element.prototype.setAttribute = function (k, v) { this.attributes[k] = String(v); };
__Element.prototype.getAttribute = function (k) { return k in this.attributes ? this.attributes[k] : null; };
__Element.prototype.appendChild = function (c) { this.childNodes.push(c); return c; };
var document = {
  createElementNS: function (ns, name) { return new __Element(ns, name); },
  createTextNode: function (t) { return {nodeType: 3, data: t, textContent: t}; }
};
var setTimeout = function () { return 0; };
var clearTimeout = function () {};
)JS";

const char* kAfter = R"JS(
if (!window.luaGenerator && Blockly.Lua) {
  window.luaGenerator = Blockly.Lua.luaGenerator || Blockly.Lua;
}
window.ppucRegisterBlocks();
)JS";

const char* kGenerate = R"JS(
(function (json) {
  Blockly.Events.disable();
  var workspace = new Blockly.Workspace();
  try {
    Blockly.serialization.workspaces.load(JSON.parse(json), workspace);
    return window.luaGenerator.workspaceToCode(workspace);
  } finally {
    workspace.dispose();
    Blockly.Events.enable();
  }
})
)JS";

} // namespace

struct BlocklyLua::Engine {
    QJSEngine js;
    QJSValue generate;
};

BlocklyLua::BlocklyLua() = default;
BlocklyLua::~BlocklyLua() = default;

BlocklyLua& BlocklyLua::shared()
{
    static BlocklyLua instance;
    return instance;
}

void BlocklyLua::load()
{
    m_loaded = true;
    // Blockly's compiled code declares functions after their first use, which is valid
    // JavaScript; Qt would note each of them.
    QLoggingCategory::setFilterRules(QStringLiteral("qt.qml.usedbeforedeclared=false"));
    // QJSEngine needs an application object; ppuc-config has none of its own.
    if (!QCoreApplication::instance()) {
        static int argc = 1;
        static char name[] = "ppuc-config";
        static char* argv[] = {name, nullptr};
        static QCoreApplication application(argc, argv);
    }
    m_engine = std::make_unique<Engine>();
    const auto run = [this](const QString& code, const QString& name) {
        const QJSValue result = m_engine->js.evaluate(code, name);
        if (result.isError()) {
            m_loadError = (name + QStringLiteral(": ") + result.toString()).toStdString();
            return false;
        }
        return true;
    };
    if (!run(QString::fromLatin1(kPrelude), QStringLiteral("prelude"))) {
        return;
    }
    for (const char* file : {"blockly_compressed.js", "msg/en.js", "blocks_compressed.js",
                             "lua_compressed.js", "ppuc-blocks.js"}) {
        QFile source(QStringLiteral(":/blockly/") + QString::fromLatin1(file));
        if (!source.open(QIODevice::ReadOnly)) {
            m_loadError = std::string("missing ") + file;
            return;
        }
        if (!run(QString::fromUtf8(source.readAll()), QString::fromLatin1(file))) {
            return;
        }
    }
    if (!run(QString::fromLatin1(kAfter), QStringLiteral("register"))) {
        return;
    }
    m_engine->generate = m_engine->js.evaluate(QString::fromLatin1(kGenerate));
}

BlocklyLua::Result BlocklyLua::generate(const std::string& blocksJson)
{
    if (!m_loaded) {
        load();
    }
    Result result;
    if (!m_loadError.empty() || !m_engine || !m_engine->generate.isCallable()) {
        result.error = m_loadError.empty() ? "Blockly cannot be loaded" : m_loadError;
        return result;
    }
    const QJSValue lua = m_engine->generate.call(
        {QJSValue(QString::fromUtf8(blocksJson.data(), static_cast<qsizetype>(blocksJson.size())))});
    if (lua.isError()) {
        result.error = lua.toString().toStdString();
        return result;
    }
    const QByteArray bytes = lua.toString().toUtf8();
    result.lua.assign(bytes.constData(), static_cast<std::size_t>(bytes.size()));
    result.ok = true;
    return result;
}

} // namespace ppucconfig::blockly
