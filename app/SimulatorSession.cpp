#include "SimulatorSession.h"

#include "UnixStream.h"
#include "Run.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTimer>

namespace ppucconfig::app {

SimulatorSession::SimulatorSession(QObject* parent)
    : QObject(parent)
{
    m_connectTimer = new QTimer(this);
    m_connectTimer->setInterval(100);
    connect(m_connectTimer, &QTimer::timeout, this, &SimulatorSession::connectState);
    // The views are drawn at most about 30 times a second, however fast the events come.
    m_notifyTimer = new QTimer(this);
    m_notifyTimer->setInterval(33);
    connect(m_notifyTimer, &QTimer::timeout, this, [this] {
        if (m_dirty) {
            m_dirty = false;
            Q_EMIT stateChanged();
        }
    });
}

SimulatorSession::~SimulatorSession() { stop(); }

bool SimulatorSession::running() const
{
    return m_simulator && m_simulator->state() != QProcess::NotRunning;
}

QString SimulatorSession::busPort() const
{
    return m_socket.isEmpty() ? QString() : QStringLiteral("sim:") + m_socket;
}

bool SimulatorSession::listening() const
{
    return running() && !m_socket.isEmpty() && QFileInfo::exists(m_socket);
}

bool SimulatorSession::start(const QString& simulator, const QString& gameFolder,
    const QString& ppucPinmame, const QStringList& ppucArguments, QString* error)
{
    stop();
    const QString config = QDir(gameFolder).filePath(QStringLiteral("io-boards.yaml"));
    if (!QFileInfo(simulator).isExecutable()) {
        *error = tr("The board simulator (ppuc-io-sim) was not found.");
        return false;
    }
    if (!QFileInfo::exists(config)) {
        *error = tr("The game folder has no io-boards.yaml.");
        return false;
    }
    // A socket's path is short on every system: a folder of its own under the temporary one.
    m_dir = std::make_unique<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/ppuc-vm-XXXXXX"));
    if (!m_dir->isValid()) {
        *error = tr("No temporary folder for the simulator's socket.");
        return false;
    }
    // In the system's own form: on Windows an AF_UNIX path with backslashes, as Winsock and
    // ppuc-io-sim take it.
    m_socket = QDir::toNativeSeparators(m_dir->filePath(QStringLiteral("bus.sock")));
    m_state.clear();
    m_ppuc = ppucPinmame;
    m_ppucArguments = ppucArguments;
    m_stopping = false;
    m_connectTries = 0;

    openLogs();
    m_simulator = new QProcess(this);
    m_simulator->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_simulator, &QProcess::readyRead, this,
        [this] { readProcess(m_simulator, QStringLiteral("ppuc-io-sim: ")); });
    connect(m_simulator, &QProcess::finished, this, [this](int code) {
        if (!m_stopping) {
            Q_EMIT finished(tr("The board simulator ended (%1).").arg(code));
            stop();
        }
    });
    runInOwnProcessGroup(*m_simulator);
    m_simulator->start(
        simulator, { QStringLiteral("--config"), config, QStringLiteral("--socket"), m_socket });
    if (!m_simulator->waitForStarted(3000)) {
        *error = tr("The board simulator did not start: %1").arg(m_simulator->errorString());
        stop();
        return false;
    }
    m_connectTimer->start();
    m_notifyTimer->start();
    return true;
}

void SimulatorSession::connectState()
{
    if (!QFileInfo::exists(m_socket + QStringLiteral(".state"))) {
        if (++m_connectTries > 50) {
            m_connectTimer->stop();
            Q_EMIT finished(tr("The board simulator did not open its state socket."));
            stop();
        }
        return;
    }
    m_connectTimer->stop();
    m_stateSocket = new UnixStream(this);
    connect(m_stateSocket, &UnixStream::readyRead, this, &SimulatorSession::readState);
    if (!m_stateSocket->connectTo(m_socket + QStringLiteral(".state"), 2000)) {
        Q_EMIT finished(
            tr("Cannot read the board simulator: %1").arg(m_stateSocket->errorString()));
        stop();
        return;
    }
    send(QStringLiteral(R"({"cmd":"subscribe"})"));
    showFrames(m_frames);

    if (m_ppuc.isEmpty()) {
        return;
    }
    m_game = new QProcess(this);
    m_game->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_game, &QProcess::readyRead, this, [this] { readProcess(m_game, QString()); });
    connect(m_game, &QProcess::finished, this, [this](int code) {
        if (!m_stopping) {
            const QString why = tr("ppuc-pinmame ended (%1); the boards keep running.").arg(code);
            writeLine(m_gameLog.get(), why.toUtf8());
            Q_EMIT output(why);
        }
    });
    runInOwnProcessGroup(*m_game);
    m_game->start(m_ppuc,
        QStringList(m_ppucArguments) << QStringLiteral("-s") << QStringLiteral("sim:") + m_socket);
}

void SimulatorSession::readProcess(QProcess* process, const QString& prefix)
{
    QFile* log = process == m_simulator ? m_simulatorLog.get() : m_gameLog.get();
    while (process->canReadLine()) {
        const QByteArray bytes = process->readLine();
        writeLine(log, QByteArrayView(bytes).trimmed());
        const QString line = QString::fromUtf8(bytes).trimmed();
        if (!line.isEmpty()) {
            Q_EMIT output(prefix + line);
        }
    }
}

void SimulatorSession::readState()
{
    m_pending += m_stateSocket->readAll();
    qsizetype start = 0;
    for (qsizetype end = m_pending.indexOf('\n'); end >= 0; end = m_pending.indexOf('\n', start)) {
        const std::string line(
            m_pending.constData() + start, static_cast<std::size_t>(end - start));
        if (m_eventLog) {
            m_eventLog->write(line.data(), line.size());
            m_eventLog->write("\n", 1);
        }
        if (m_state.apply(line)) {
            m_dirty = true;
        }
        start = end + 1;
    }
    m_pending.remove(0, start);
}

void SimulatorSession::feed(std::string_view line)
{
    if (m_state.apply(line)) {
        Q_EMIT stateChanged();
    }
}

void SimulatorSession::send(const QString& json)
{
    if (m_stateSocket && m_stateSocket->isConnected()) {
        m_stateSocket->write(json.toUtf8() + '\n');
    }
}

void SimulatorSession::showFrames(bool on)
{
    m_frames = on;
    send(QStringLiteral(R"({"cmd":"frames","on":%1})")
            .arg(on ? QStringLiteral("true") : QStringLiteral("false")));
}

void SimulatorSession::setSwitch(int number, bool closed)
{
    send(QStringLiteral(R"({"cmd":"switch","number":%1,"closed":%2})")
            .arg(number)
            .arg(closed ? QStringLiteral("true") : QStringLiteral("false")));
}

void SimulatorSession::pulseSwitch(int number, int ms)
{
    send(QStringLiteral(R"({"cmd":"switch","number":%1,"pulseMs":%2})").arg(number).arg(ms));
}

qint64 SimulatorSession::simulatorPid() const
{
    return m_simulator ? m_simulator->processId() : 0;
}

void SimulatorSession::stop()
{
    m_stopping = true;
    m_connectTimer->stop();
    if (m_game) {
        const qint64 pid = m_game->processId();
        m_game->terminate();
        if (!m_game->waitForFinished(2000)) {
            m_game->kill();
            m_game->waitForFinished(1000);
        }
        endProcessGroup(pid);
        m_game->deleteLater();
        m_game = nullptr;
    }
    if (m_stateSocket) {
        send(QStringLiteral(R"({"cmd":"quit"})"));
        m_stateSocket->close();
        m_stateSocket->deleteLater();
        m_stateSocket = nullptr;
    }
    if (m_simulator) {
        const qint64 pid = m_simulator->processId();
        if (!m_simulator->waitForFinished(1500)) {
            m_simulator->terminate();
            if (!m_simulator->waitForFinished(2000)) {
                m_simulator->kill();
                m_simulator->waitForFinished(1000);
            }
        }
        // Its board processes, should any be left.
        endProcessGroup(pid);
        m_simulator->deleteLater();
        m_simulator = nullptr;
    }
    m_notifyTimer->stop();
    m_pending.clear();
    m_dir.reset();
    closeLogs();
}

void SimulatorSession::openLogs()
{
    closeLogs();
    if (m_logFolder.isEmpty() || !QDir().mkpath(m_logFolder)) {
        return;
    }
    auto open = [this](const char* name) {
        auto file = std::make_unique<QFile>(QDir(m_logFolder).filePath(QString::fromLatin1(name)));
        return file->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)
            ? std::move(file)
            : nullptr;
    };
    m_simulatorLog = open("ppuc-io-sim.log");
    m_gameLog = open(m_ppuc.isEmpty() ? "ppuc-bus.log" : "ppuc-pinmame.log");
    m_eventLog = std::make_unique<io::GzipWriter>();
    if (!m_eventLog->open(QDir(m_logFolder).filePath(QStringLiteral("events.jsonl.gz")).toStdU16String())) {
        m_eventLog.reset();
    }
    const QByteArray started = QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8();
    writeLine(m_simulatorLog.get(), "# started " + started);
    writeLine(m_gameLog.get(), "# started " + started);
}

void SimulatorSession::logHost(const QString& line)
{
    writeLine(m_gameLog.get(), line.toUtf8());
}

void SimulatorSession::closeLogs()
{
    m_simulatorLog.reset();
    m_gameLog.reset();
    m_eventLog.reset();
}

void SimulatorSession::writeLine(QFile* file, QByteArrayView line)
{
    if (file && !line.isEmpty()) {
        file->write(line.data(), line.size());
        file->write("\n", 1);
        // Line by line: the log is read while the run goes on, or after a crash.
        file->flush();
    }
}

} // namespace ppucconfig::app
