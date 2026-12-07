#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QWidget>

class QTcpServer;
class QTcpSocket;
class QTimer;
class QWebView;

namespace ppucconfig::app {

// A Blockly rule's blocks, edited with config-tool's blocks and toolbox (blockly/BlocklyPage.h).
//
// Where Qt WebView has a backend that brings no browser of its own (macOS: the system's
// WebKit), the editor is in the window. Elsewhere, or with the environment variable
// PPUC_CONFIG_BLOCKS_IN_BROWSER set, a button opens it in the system's web browser: the tool
// serves the page on 127.0.0.1, under a key of its own, and takes its changes from there.
//
// Either way every change of the blocks comes as blocksEdited(), for the window to keep as an
// edit with undo; a change of the blocks in the tool (undo) reaches the page. The window keeps
// one editor for its life, so the page is made once and a browser's page stays connected.
class BlocklyEditor : public QWidget {
    Q_OBJECT

public:
    explicit BlocklyEditor(QWidget* parent = nullptr);
    ~BlocklyEditor() override;

    // The rule whose blocks are edited, and its blocks as the project has them now; the page
    // follows when they are not what it shows. Changes of the rule edited before still come.
    void setRule(const QString& ruleId, const QString& title, const QString& blocks);
    // No rule is edited: a page in a web browser says so, and its changes are not taken.
    void clearRule();
    [[nodiscard]] const QString& ruleId() const { return m_rule; }
    // Whether the blocks are edited in the window (Qt WebView), not in a web browser.
    [[nodiscard]] bool isEmbedded() const { return m_view != nullptr; }
    // The page's address for a web browser; the tool starts serving it. Empty when it cannot.
    [[nodiscard]] QString browserUrl();
    // Whether this build and platform edit the blocks in the window.
    [[nodiscard]] static bool embeddedAvailable();

Q_SIGNALS:
    void blocksEdited(const QString& ruleId, const QString& blocks);

private:
    void changed(const QString& ruleId, const QString& blocks);
    // The embedded page: its changes, and the blocks loaded into it.
    void pollView();
    void loadIntoView();
    // The web browser's page.
    void readRequest(QTcpSocket* socket);
    void answer(QTcpSocket* socket, const QByteArray& method, const QByteArray& target,
                const QByteArray& body);

    QString m_rule;
    QString m_title;
    QString m_blocks;
    // Counts the changes of the blocks, from the tool and from the page, for a browser's page.
    int m_version = 0;

    QWebView* m_view = nullptr;
    bool m_viewReady = false;
    QTimer* m_poll = nullptr;

    QTcpServer* m_server = nullptr;
    QString m_key;
    QHash<QTcpSocket*, QByteArray> m_requests;
};

} // namespace ppucconfig::app
