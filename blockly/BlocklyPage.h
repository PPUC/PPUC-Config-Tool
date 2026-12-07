#pragma once

#include <QString>

namespace ppucconfig::blockly {

// The Blockly editor as one HTML page, for Qt WebView in the window or a web browser: Blockly,
// config-tool's PPUC blocks and toolbox, and libs/blockly/ppuc-editor.js, from the program's
// resources, nothing loaded from elsewhere.
struct PageOptions {
    // The rule's blocks (its blockly.json); empty for none.
    QString blocks;
    QString ruleId;
    // The page's title in a web browser.
    QString title;
    // The tool's address ("http://127.0.0.1:<port>/<key>") for a page in a web browser; empty
    // inside the window.
    QString server;
    int version = 0;
};

// The page; empty when a part is missing from the resources (`error` says which).
[[nodiscard]] QString editorPage(const PageOptions& options, QString* error = nullptr);

} // namespace ppucconfig::blockly
