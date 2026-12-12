#include "BlocklyEditor.h"

#include <QDesktopServices>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

#ifdef PPUC_CONFIG_WEBVIEW
#include <QtWebView/QWebView>
#include <QtWebView/QWebViewLoadingInfo>
#endif

#include "BlocklyPage.h"

namespace ppucconfig::app {

namespace {

#ifdef PPUC_CONFIG_WEBVIEW
// A text as a JavaScript string literal, for the page in the window.
QString jsString(const QString& text)
{
    const QByteArray array = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(array.mid(1, array.size() - 2));
}
#endif

// The browser's page asks once a second; a request larger than a rule's blocks can be is
// not one of its.
constexpr qsizetype kMaxRequest = 16 * 1024 * 1024;

} // namespace

bool BlocklyEditor::embeddedAvailable()
{
#ifdef PPUC_CONFIG_WEBVIEW
    if (!qEnvironmentVariableIsEmpty("PPUC_CONFIG_BLOCKS_IN_BROWSER")) {
        return false;
    }
    // Not without a screen (the tests' offscreen platform).
    const QString platform = QGuiApplication::platformName();
    return platform != QLatin1String("offscreen") && platform != QLatin1String("minimal");
#else
    return false;
#endif
}

BlocklyEditor::BlocklyEditor(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("blocklyEditor"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
#ifdef PPUC_CONFIG_WEBVIEW
    if (embeddedAvailable()) {
        m_view = new QWebView(static_cast<QWindow*>(nullptr));
        QWidget* container = QWidget::createWindowContainer(m_view, this);
        container->setObjectName(QStringLiteral("blocklyView"));
        container->setMinimumSize(320, 240);
        layout->addWidget(container, 1);
        connect(m_view, &QWebView::loadingChanged, this, [this](const QWebViewLoadingInfo& info) {
            if (info.status() == QWebViewLoadingInfo::LoadStatus::Succeeded) {
                m_viewReady = true;
                loadIntoView();
            }
        });
        // The page is made once, without blocks; each rule's are loaded into it.
        m_view->loadHtml(blockly::editorPage({}), QUrl(QStringLiteral("https://ppuc.invalid/")));
        m_poll = new QTimer(this);
        m_poll->setInterval(300);
        connect(m_poll, &QTimer::timeout, this, &BlocklyEditor::pollView);
        m_poll->start();
        return;
    }
#endif
    auto* note = new QLabel(
        tr("The blocks are edited in your web browser: the tool shows them there and keeps "
           "every change at once, with undo here. Keep the tool open while you edit."),
        this);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* open = new QPushButton(tr("Edit the Blocks in the Browser"), this);
    open->setObjectName(QStringLiteral("openBlocksInBrowser"));
    connect(open, &QPushButton::clicked, this, [this] {
        const QString url = browserUrl();
        if (!url.isEmpty()) {
            QDesktopServices::openUrl(QUrl(url));
        }
    });
    layout->addWidget(open, 0, Qt::AlignLeft);
    layout->addStretch(1);
}

BlocklyEditor::~BlocklyEditor() = default;

void BlocklyEditor::setRule(const QString& ruleId, const QString& title, const QString& blocks)
{
    const bool sameRule = ruleId == m_rule;
    if (sameRule && blocks == m_blocks) {
        return;
    }
    if (!sameRule) {
        // What the page changed for the rule before comes first.
        pollView();
    }
    m_rule = ruleId;
    m_title = title;
    m_blocks = blocks;
    ++m_version;
    loadIntoView();
}

void BlocklyEditor::clearRule()
{
    if (m_rule.isEmpty()) {
        return;
    }
    pollView();
    m_rule.clear();
    m_title.clear();
    m_blocks.clear();
    ++m_version;
}

void BlocklyEditor::changed(const QString& ruleId, const QString& blocks)
{
    if (ruleId.isEmpty() || blocks.isEmpty()) {
        return;
    }
    if (ruleId == m_rule) {
        if (blocks == m_blocks) {
            return;
        }
        m_blocks = blocks;
        ++m_version;
    }
    Q_EMIT blocksEdited(ruleId, blocks);
}

void BlocklyEditor::pollView()
{
#ifdef PPUC_CONFIG_WEBVIEW
    if (!m_view || !m_viewReady || m_rule.isEmpty()) {
        return;
    }
    // The answer comes later; it belongs to the rule shown now.
    const QString rule = m_rule;
    QPointer<BlocklyEditor> self(this);
    m_view->runJavaScript(QStringLiteral("window.ppucEditor ? ppucEditor.take() : ''"),
                          [self, rule](const QVariant& result) {
                              if (self) {
                                  self->changed(rule, result.toString());
                              }
                          });
#endif
}

void BlocklyEditor::loadIntoView()
{
#ifdef PPUC_CONFIG_WEBVIEW
    if (!m_view || !m_viewReady) {
        return;
    }
    m_view->runJavaScript(QStringLiteral("window.ppucEditor && ppucEditor.load(%1)")
                              .arg(jsString(m_rule.isEmpty() ? QString() : m_blocks)));
#endif
}

QString BlocklyEditor::browserUrl()
{
    if (!m_server) {
        m_server = new QTcpServer(this);
        if (!m_server->listen(QHostAddress::LocalHost, 0)) {
            delete m_server;
            m_server = nullptr;
            return {};
        }
        // Only the page the tool opened: another program on the machine does not know the key.
        m_key = QString::number(QRandomGenerator::system()->generate64(), 16);
        connect(m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* socket = m_server->nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { readRequest(socket); });
                connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
                    m_requests.remove(socket);
                    socket->deleteLater();
                });
            }
        });
    }
    return QStringLiteral("http://127.0.0.1:%1/%2/").arg(m_server->serverPort()).arg(m_key);
}

void BlocklyEditor::readRequest(QTcpSocket* socket)
{
    QByteArray& request = m_requests[socket];
    request += socket->readAll();
    if (request.size() > kMaxRequest) {
        m_requests.remove(socket);
        socket->abort();
        return;
    }
    const qsizetype headerEnd = request.indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        return;
    }
    const QList<QByteArray> lines = request.left(headerEnd).split('\n');
    const QList<QByteArray> start = lines.value(0).trimmed().split(' ');
    qsizetype length = 0;
    for (const QByteArray& line : lines.mid(1)) {
        const qsizetype colon = line.indexOf(':');
        if (colon > 0 && line.left(colon).trimmed().toLower() == "content-length") {
            length = line.mid(colon + 1).trimmed().toLongLong();
        }
    }
    if (request.size() < headerEnd + 4 + length) {
        return;
    }
    const QByteArray body = request.mid(headerEnd + 4, length);
    m_requests.remove(socket);
    answer(socket, start.value(0), start.value(1), body);
}

void BlocklyEditor::answer(QTcpSocket* socket, const QByteArray& method, const QByteArray& target,
                           const QByteArray& body)
{
    const auto reply = [socket](int status, const QByteArray& type, const QByteArray& content) {
        const QByteArray reason = status == 200   ? "OK"
                                  : status == 404 ? "Not Found"
                                  : status == 409 ? "Conflict"
                                                  : "Gone";
        QByteArray response = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reason + "\r\n";
        response += "Content-Type: " + type + "\r\nContent-Length: " +
                    QByteArray::number(content.size()) +
                    "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" + content;
        socket->write(response);
        socket->disconnectFromHost();
    };
    const QUrl url(QString::fromUtf8(target));
    const QString prefix = QLatin1Char('/') + m_key;
    QString path = url.path();
    if (m_key.isEmpty() || !path.startsWith(prefix)) {
        reply(404, "text/plain", "not here");
        return;
    }
    path = path.mid(prefix.size());
    if (path.isEmpty() || path == QLatin1String("/")) {
        if (m_rule.isEmpty()) {
            reply(410, "text/plain; charset=utf-8",
                  tr("The tool shows no Blockly rule now.").toUtf8());
            return;
        }
        blockly::PageOptions page;
        page.blocks = m_blocks;
        page.ruleId = m_rule;
        page.title = m_title;
        page.server = QStringLiteral("http://127.0.0.1:%1%2")
                          .arg(m_server->serverPort())
                          .arg(prefix);
        page.version = m_version;
        reply(200, "text/html; charset=utf-8", blockly::editorPage(page).toUtf8());
        return;
    }
    // The page's rule: another one is shown now, or none.
    const QString rule = QUrlQuery(url).queryItemValue(QStringLiteral("rule"),
                                                       QUrl::FullyDecoded);
    if (m_rule.isEmpty()) {
        reply(410, "text/plain", "no rule");
        return;
    }
    if (rule != m_rule) {
        reply(409, "text/plain", "another rule");
        return;
    }
    if (path == QLatin1String("/version")) {
        reply(200, "text/plain", QByteArray::number(m_version));
    } else if (path == QLatin1String("/blocks") && method == "POST") {
        changed(m_rule, QString::fromUtf8(body));
        reply(200, "text/plain", QByteArray::number(m_version));
    } else if (path == QLatin1String("/blocks")) {
        reply(200, "application/json", m_blocks.toUtf8());
    } else {
        reply(404, "text/plain", "not here");
    }
}

} // namespace ppucconfig::app
