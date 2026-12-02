#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

namespace ppucconfig::app {

// lua-language-server (LuaLS) for the rules editor: the program, started on a workspace folder
// (lsp/LuaWorkspace.h), spoken to by the Language Server Protocol over its standard input and
// output. Paths are relative to the workspace ("rules/0600-mode-river.lua"); lines and columns
// count from 0, as the protocol's do.
class LuaLanguageServer : public QObject {
    Q_OBJECT

public:
    struct Diagnostic {
        int line = 0;
        int column = 0;
        bool error = false;
        QString message;
    };

    explicit LuaLanguageServer(QObject* parent = nullptr);
    // Asks the server to end, and ends it when it does not.
    ~LuaLanguageServer() override;

    // The program from the setting, else lua-language-server on the PATH or where Homebrew and
    // the usual installs put it; empty when there is none.
    [[nodiscard]] static QString find(const QString& setting);

    // Starts the program on the folder; what is sent before the server answers waits for it.
    bool start(const QString& program, const QString& folder);
    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] const QString& folder() const { return m_folder; }

    void open(const QString& path, const QString& text);
    void change(const QString& path, const QString& text);
    // Files of the workspace written or removed outside the open document.
    void filesChanged(const QStringList& paths);
    // A request; its answer comes as hoverReady or definitionReady with the returned ID.
    int hover(const QString& path, int line, int column);
    int definition(const QString& path, int line, int column);

    // The path of a URI the server sent, relative to the workspace when it is in it.
    [[nodiscard]] QString pathOf(const QString& uri) const;

Q_SIGNALS:
    void diagnostics(const QString& path, const QList<ppucconfig::app::LuaLanguageServer::Diagnostic>& found);
    void hoverReady(int id, const QString& text);
    // An empty path when there is no definition.
    void definitionReady(int id, const QString& path, int line);
    void failed(const QString& message);

private:
    int request(const QString& method, const QJsonObject& params);
    void notify(const QString& method, const QJsonObject& params);
    void send(const QJsonObject& message, bool beforeInitialized = false);
    void read();
    void handle(const QJsonObject& message);
    [[nodiscard]] QString uriOf(const QString& path) const;
    [[nodiscard]] static QJsonObject position(const QString& uri, int line, int column);

    QProcess* m_process = nullptr;
    QString m_folder;
    QByteArray m_buffer;
    int m_nextId = 1;
    int m_initializeId = 0;
    bool m_initialized = false;
    QList<QJsonObject> m_waiting;
    QMap<QString, int> m_versions;
    QMap<int, QString> m_pending;
};

} // namespace ppucconfig::app
