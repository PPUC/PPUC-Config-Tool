#include "BlocklyPage.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

namespace ppucconfig::blockly {

namespace {

// A text for a <script> element: what would end it early is written as JavaScript reads it
// the same ("<\/script" in a string, a regular expression or a comment).
QString scriptText(QString text)
{
    return text.replace(QStringLiteral("</script"), QStringLiteral("<\\/script"),
                        Qt::CaseInsensitive);
}

} // namespace

QString editorPage(const PageOptions& options, QString* error)
{
    QJsonObject page;
    // The blocks as an object, or null; a text that is no JSON object stays a text, which the
    // page then fails to load and shows empty.
    const QJsonDocument blocks = QJsonDocument::fromJson(options.blocks.toUtf8());
    page.insert(QStringLiteral("blocks"), blocks.isObject() ? QJsonValue(blocks.object())
                                                            : QJsonValue(QJsonValue::Null));
    page.insert(QStringLiteral("rule"), options.ruleId);
    page.insert(QStringLiteral("server"), options.server);
    page.insert(QStringLiteral("version"), options.version);

    QString html = QStringLiteral(
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>%1</title><style>"
        "html,body{margin:0;height:100%;overflow:hidden;font-family:sans-serif}"
        "#blocks{position:absolute;inset:0}"
        "#note{position:absolute;top:0;left:0;right:0;z-index:1000;display:none;padding:6px 10px;"
        "background:#b02020;color:#fff}"
        "</style></head><body><div id=\"blocks\"></div><div id=\"note\"></div>\n")
                       .arg(options.title.toHtmlEscaped());
    html += QStringLiteral("<script>window.ppucPage = ") +
            scriptText(QString::fromUtf8(QJsonDocument(page).toJson(QJsonDocument::Compact))) +
            QStringLiteral(";</script>\n");
    for (const char* file : {"blockly_compressed.js", "msg/en.js", "blocks_compressed.js",
                             "lua_compressed.js", "ppuc-blocks.js", "ppuc-toolbox.js",
                             "ppuc-editor.js"}) {
        QFile source(QStringLiteral(":/blockly/") + QString::fromLatin1(file));
        if (!source.open(QIODevice::ReadOnly)) {
            if (error) {
                *error = QStringLiteral("missing ") + QString::fromLatin1(file);
            }
            return {};
        }
        html += QStringLiteral("<script>") + scriptText(QString::fromUtf8(source.readAll())) +
                QStringLiteral("</script>\n");
    }
    html += QStringLiteral("</body></html>\n");
    return html;
}

} // namespace ppucconfig::blockly
