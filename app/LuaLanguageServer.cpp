#include "LuaLanguageServer.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QUrl>

namespace ppucconfig::app {

namespace {

// Markdown as the server writes it, made plain for a tool tip: code fences go, the rest stays.
QString plain(QString text)
{
    QStringList lines;
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        if (!line.startsWith(QLatin1String("```"))) {
            lines << line;
        }
    }
    return lines.join(QLatin1Char('\n')).trimmed();
}

QString hoverText(const QJsonValue& contents)
{
    if (contents.isString()) {
        return plain(contents.toString());
    }
    if (contents.isObject()) {
        return plain(contents.toObject().value(QStringLiteral("value")).toString());
    }
    QStringList parts;
    for (const QJsonValue& part : contents.toArray()) {
        parts << hoverText(part);
    }
    return parts.join(QStringLiteral("\n\n"));
}

} // namespace

LuaLanguageServer::LuaLanguageServer(QObject* parent)
    : QObject(parent)
{
}

LuaLanguageServer::~LuaLanguageServer()
{
    // What the server still says while it ends goes nowhere: the widgets listening may be
    // being destroyed with it (a QWidget deletes its children before it disconnects).
    blockSignals(true);
    if (m_process) {
        m_process->disconnect(this);
    }
    if (!m_process || m_process->state() == QProcess::NotRunning) {
        return;
    }
    if (m_initialized) {
        request(QStringLiteral("shutdown"), {});
        notify(QStringLiteral("exit"), {});
        m_process->closeWriteChannel();
        if (m_process->waitForFinished(1500)) {
            return;
        }
    }
    m_process->kill();
    m_process->waitForFinished(1000);
}

QString LuaLanguageServer::find(const QString& setting)
{
    if (!setting.isEmpty()) {
        return QFileInfo(setting).isExecutable() ? setting : QString();
    }
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("lua-language-server"));
    if (!onPath.isEmpty()) {
        return onPath;
    }
    for (const QString& candidate :
         {QStringLiteral("/opt/homebrew/bin/lua-language-server"),
          QStringLiteral("/usr/local/bin/lua-language-server"),
          QDir::homePath() + QStringLiteral("/.local/bin/lua-language-server"),
          QDir::homePath() + QStringLiteral("/.local/share/nvim/mason/bin/lua-language-server")}) {
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }
    return {};
}

bool LuaLanguageServer::start(const QString& program, const QString& folder)
{
    m_folder = QFileInfo(folder).canonicalFilePath();
    if (m_folder.isEmpty()) {
        m_folder = folder;
    }
    m_process = new QProcess(this);
    m_process->setProgram(program);
    m_process->setWorkingDirectory(m_folder);
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &LuaLanguageServer::read);
    // What the server logs is not shown; it would fill the pipe otherwise.
    connect(m_process, &QProcess::readyReadStandardError, this,
            [this] { m_process->readAllStandardError(); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            Q_EMIT failed(tr("lua-language-server does not start: %1").arg(m_process->errorString()));
        }
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (status == QProcess::CrashExit || code != 0) {
            Q_EMIT failed(tr("lua-language-server ended (exit code %1)").arg(code));
        }
    });
    m_process->start();
    if (!m_process->waitForStarted(5000)) {
        return false;
    }

    const QString root = uriOf(QString());
    QJsonObject textDocument{
        {QStringLiteral("publishDiagnostics"), QJsonObject{}},
        {QStringLiteral("hover"),
         QJsonObject{{QStringLiteral("contentFormat"),
                      QJsonArray{QStringLiteral("markdown"), QStringLiteral("plaintext")}}}},
        {QStringLiteral("definition"), QJsonObject{}},
        {QStringLiteral("synchronization"), QJsonObject{{QStringLiteral("didSave"), false}}},
    };
    QJsonObject params{
        {QStringLiteral("processId"), static_cast<int>(QCoreApplication::applicationPid())},
        {QStringLiteral("rootUri"), root},
        {QStringLiteral("workspaceFolders"),
         QJsonArray{QJsonObject{{QStringLiteral("uri"), root},
                                {QStringLiteral("name"), QFileInfo(m_folder).fileName()}}}},
        {QStringLiteral("capabilities"),
         QJsonObject{{QStringLiteral("textDocument"), textDocument},
                     {QStringLiteral("workspace"),
                      QJsonObject{{QStringLiteral("workspaceFolders"), true},
                                  {QStringLiteral("didChangeWatchedFiles"), QJsonObject{}}}}}},
    };
    m_initializeId = m_nextId++;
    send(QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                     {QStringLiteral("id"), m_initializeId},
                     {QStringLiteral("method"), QStringLiteral("initialize")},
                     {QStringLiteral("params"), params}},
         true);
    return true;
}

bool LuaLanguageServer::isRunning() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

void LuaLanguageServer::open(const QString& path, const QString& text)
{
    m_versions[path] = 1;
    notify(QStringLiteral("textDocument/didOpen"),
           {{QStringLiteral("textDocument"),
             QJsonObject{{QStringLiteral("uri"), uriOf(path)},
                         {QStringLiteral("languageId"), QStringLiteral("lua")},
                         {QStringLiteral("version"), 1},
                         {QStringLiteral("text"), text}}}});
}

void LuaLanguageServer::change(const QString& path, const QString& text)
{
    if (!m_versions.contains(path)) {
        open(path, text);
        return;
    }
    const int version = ++m_versions[path];
    notify(QStringLiteral("textDocument/didChange"),
           {{QStringLiteral("textDocument"),
             QJsonObject{{QStringLiteral("uri"), uriOf(path)},
                         {QStringLiteral("version"), version}}},
            {QStringLiteral("contentChanges"),
             QJsonArray{QJsonObject{{QStringLiteral("text"), text}}}}});
}

void LuaLanguageServer::filesChanged(const QStringList& paths)
{
    QJsonArray changes;
    for (const QString& path : paths) {
        const bool gone = !QFileInfo::exists(QDir(m_folder).filePath(path));
        // 2: changed, 3: deleted
        changes.append(QJsonObject{{QStringLiteral("uri"), uriOf(path)},
                                   {QStringLiteral("type"), gone ? 3 : 2}});
    }
    if (!changes.isEmpty()) {
        notify(QStringLiteral("workspace/didChangeWatchedFiles"),
               {{QStringLiteral("changes"), changes}});
    }
}

int LuaLanguageServer::hover(const QString& path, int line, int column)
{
    const int id = request(QStringLiteral("textDocument/hover"), position(uriOf(path), line, column));
    m_pending[id] = QStringLiteral("hover");
    return id;
}

int LuaLanguageServer::definition(const QString& path, int line, int column)
{
    const int id =
        request(QStringLiteral("textDocument/definition"), position(uriOf(path), line, column));
    m_pending[id] = QStringLiteral("definition");
    return id;
}

QString LuaLanguageServer::pathOf(const QString& uri) const
{
    const QString file = QUrl(uri).toLocalFile();
    const QString canonical = QFileInfo(file).canonicalFilePath();
    const QString local = canonical.isEmpty() ? file : canonical;
    if (local.startsWith(m_folder + QLatin1Char('/'))) {
        return local.mid(m_folder.size() + 1);
    }
    return local;
}

int LuaLanguageServer::request(const QString& method, const QJsonObject& params)
{
    const int id = m_nextId++;
    send({{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
          {QStringLiteral("id"), id},
          {QStringLiteral("method"), method},
          {QStringLiteral("params"), params}});
    return id;
}

void LuaLanguageServer::notify(const QString& method, const QJsonObject& params)
{
    send({{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
          {QStringLiteral("method"), method},
          {QStringLiteral("params"), params}});
}

void LuaLanguageServer::send(const QJsonObject& message, bool beforeInitialized)
{
    if (!m_initialized && !beforeInitialized) {
        m_waiting.append(message);
        return;
    }
    if (!isRunning()) {
        return;
    }
    const QByteArray body = QJsonDocument(message).toJson(QJsonDocument::Compact);
    m_process->write("Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
}

void LuaLanguageServer::read()
{
    m_buffer += m_process->readAllStandardOutput();
    for (;;) {
        const int end = m_buffer.indexOf("\r\n\r\n");
        if (end < 0) {
            return;
        }
        int length = -1;
        for (const QByteArray& header : m_buffer.left(end).split('\n')) {
            const QByteArray line = header.trimmed();
            if (line.toLower().startsWith("content-length:")) {
                length = line.mid(15).trimmed().toInt();
            }
        }
        if (length < 0) {
            m_buffer.remove(0, end + 4);
            continue;
        }
        if (m_buffer.size() < end + 4 + length) {
            return;
        }
        const QByteArray body = m_buffer.mid(end + 4, length);
        m_buffer.remove(0, end + 4 + length);
        const QJsonDocument document = QJsonDocument::fromJson(body);
        if (document.isObject()) {
            handle(document.object());
        }
    }
}

void LuaLanguageServer::handle(const QJsonObject& message)
{
    const QString method = message.value(QStringLiteral("method")).toString();
    const QJsonValue id = message.value(QStringLiteral("id"));
    if (!method.isEmpty()) {
        if (method == QLatin1String("textDocument/publishDiagnostics")) {
            const QJsonObject params = message.value(QStringLiteral("params")).toObject();
            QList<Diagnostic> found;
            for (const QJsonValue& value : params.value(QStringLiteral("diagnostics")).toArray()) {
                const QJsonObject item = value.toObject();
                const int severity = item.value(QStringLiteral("severity")).toInt(1);
                // 1 error, 2 warning; information and hints are left out.
                if (severity > 2) {
                    continue;
                }
                const QJsonObject start = item.value(QStringLiteral("range"))
                                              .toObject()
                                              .value(QStringLiteral("start"))
                                              .toObject();
                found.append({start.value(QStringLiteral("line")).toInt(),
                              start.value(QStringLiteral("character")).toInt(), severity == 1,
                              item.value(QStringLiteral("message")).toString()});
            }
            Q_EMIT diagnostics(pathOf(params.value(QStringLiteral("uri")).toString()), found);
        } else if (!id.isUndefined()) {
            // A request of the server's (configuration, capability registration): answered with
            // nothing, which leaves its defaults and the workspace's .luarc.json in force.
            const bool configuration = method == QLatin1String("workspace/configuration");
            QJsonArray empty;
            if (configuration) {
                const int items = message.value(QStringLiteral("params"))
                                      .toObject()
                                      .value(QStringLiteral("items"))
                                      .toArray()
                                      .size();
                for (int i = 0; i < items; ++i) {
                    empty.append(QJsonValue::Null);
                }
            }
            send({{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                  {QStringLiteral("id"), id},
                  {QStringLiteral("result"), configuration ? QJsonValue(empty) : QJsonValue()}},
                 true);
        }
        return;
    }

    const int number = id.toInt();
    if (number == m_initializeId && !m_initialized) {
        m_initialized = true;
        send({{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
              {QStringLiteral("method"), QStringLiteral("initialized")},
              {QStringLiteral("params"), QJsonObject{}}});
        const QList<QJsonObject> waiting = m_waiting;
        m_waiting.clear();
        for (const QJsonObject& queued : waiting) {
            send(queued);
        }
        return;
    }
    const QString kind = m_pending.take(number);
    const QJsonValue result = message.value(QStringLiteral("result"));
    if (kind == QLatin1String("hover")) {
        Q_EMIT hoverReady(number, result.isObject()
                                      ? hoverText(result.toObject().value(QStringLiteral("contents")))
                                      : QString());
    } else if (kind == QLatin1String("definition")) {
        QJsonObject location;
        if (result.isArray() && !result.toArray().isEmpty()) {
            location = result.toArray().first().toObject();
        } else if (result.isObject()) {
            location = result.toObject();
        }
        // A Location (uri, range), or a LocationLink (targetUri, targetSelectionRange).
        const bool link = location.contains(QStringLiteral("targetUri"));
        const QString uri =
            location.value(link ? QStringLiteral("targetUri") : QStringLiteral("uri")).toString();
        const int line = location
                             .value(link ? QStringLiteral("targetSelectionRange")
                                         : QStringLiteral("range"))
                             .toObject()
                             .value(QStringLiteral("start"))
                             .toObject()
                             .value(QStringLiteral("line"))
                             .toInt();
        Q_EMIT definitionReady(number, uri.isEmpty() ? QString() : pathOf(uri), line);
    }
}

QString LuaLanguageServer::uriOf(const QString& path) const
{
    return QUrl::fromLocalFile(path.isEmpty() ? m_folder : QDir(m_folder).filePath(path))
        .toString();
}

QJsonObject LuaLanguageServer::position(const QString& uri, int line, int column)
{
    return {{QStringLiteral("textDocument"), QJsonObject{{QStringLiteral("uri"), uri}}},
            {QStringLiteral("position"), QJsonObject{{QStringLiteral("line"), line},
                                                     {QStringLiteral("character"), column}}}};
}

} // namespace ppucconfig::app
