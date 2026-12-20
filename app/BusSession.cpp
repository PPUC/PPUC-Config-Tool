#include "BusSession.h"
#include "Run.h"

#include <QFileInfo>

#include <algorithm>

namespace ppucconfig::app {

BusSession::BusSession(QObject* parent)
    : QObject(parent)
{
}

BusSession::~BusSession() { stop(); }

bool BusSession::running() const
{
    return m_process && m_process->state() != QProcess::NotRunning;
}

bool BusSession::start(const QString& program, const QString& port, QString* error)
{
    stop();
    if (!QFileInfo(program).isExecutable()) {
        *error = tr("ppuc-bus was not found. It comes with ppuc, beside ppuc-pinmame: choose that "
                    "ppuc-pinmame in Settings under Run.");
        return false;
    }
    if (port.isEmpty()) {
        *error = tr("Choose the serial port of the USB-RS485 adapter.");
        return false;
    }
    m_port = port;
    m_ready = false;
    m_stopping = false;
    m_pending.clear();
    m_pendingOut.clear();
    m_pendingErr.clear();
    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &BusSession::readEvents);
    connect(m_process, &QProcess::readyReadStandardError, this, &BusSession::readLog);
    connect(m_process, &QProcess::finished, this, [this](int code) {
        readEvents();
        readLog();
        const bool expected = m_stopping;
        m_ready = false;
        m_pending.clear();
        if (m_process) {
            m_process->deleteLater();
            m_process = nullptr;
        }
        Q_EMIT finished(expected ? QString() : tr("ppuc-bus ended (%1).").arg(code));
    });
    runInOwnProcessGroup(*m_process);
    m_process->start(program, {QStringLiteral("-s"), port, QStringLiteral("--json")});
    if (!m_process->waitForStarted(3000)) {
        *error = tr("ppuc-bus did not start: %1").arg(m_process->errorString());
        m_process->deleteLater();
        m_process = nullptr;
        return false;
    }
    return true;
}

void BusSession::stop()
{
    if (!m_process) {
        return;
    }
    m_stopping = true;
    QProcess* process = m_process;
    const qint64 pid = process->processId();
    if (process->state() == QProcess::Running) {
        // Everything off and the port closed: ppuc-bus does that on quit and on a closed stdin.
        process->write(QByteArray(bus::command("quit", 0).c_str()) + '\n');
        process->closeWriteChannel();
        if (!process->waitForFinished(5000)) {
            process->terminate();
            if (!process->waitForFinished(2000)) {
                process->kill();
                process->waitForFinished(1000);
            }
        }
    }
    endProcessGroup(pid);
    if (m_process) {
        m_process->deleteLater();
        m_process = nullptr;
    }
    m_ready = false;
    m_pending.clear();
}

int64_t BusSession::send(std::string_view cmd, const std::vector<bus::Argument>& args)
{
    if (!running()) {
        return 0;
    }
    const int64_t id = m_nextId++;
    m_pending.push_back(id);
    m_process->write(QByteArray::fromStdString(bus::command(cmd, id, args)) + '\n');
    return id;
}

void BusSession::readEvents()
{
    if (!m_process) {
        return;
    }
    m_pendingOut += m_process->readAllStandardOutput();
    qsizetype start = 0;
    for (qsizetype end = m_pendingOut.indexOf('\n'); end >= 0;
         end = m_pendingOut.indexOf('\n', start)) {
        const std::string line(m_pendingOut.constData() + start,
                               static_cast<std::size_t>(end - start));
        start = end + 1;
        const std::optional<bus::Event> event = bus::parseEvent(line);
        if (!event) {
            Q_EMIT log(QString::fromStdString(line));
            continue;
        }
        if (event->ev == "ready") {
            m_ready = true;
            Q_EMIT ready();
        }
        Q_EMIT busEvent(*event);
        if ((event->ev == "done" || event->ev == "error") && event->id != 0) {
            m_pending.erase(std::remove(m_pending.begin(), m_pending.end(), event->id),
                            m_pending.end());
            Q_EMIT commandDone(event->id, event->ev == "done",
                               QString::fromStdString(event->text("message")));
        } else if (event->ev == "error") {
            Q_EMIT log(QString::fromStdString(event->text("message")));
        }
    }
    m_pendingOut.remove(0, start);
}

void BusSession::readLog()
{
    if (!m_process) {
        return;
    }
    m_pendingErr += m_process->readAllStandardError();
    qsizetype start = 0;
    for (qsizetype end = m_pendingErr.indexOf('\n'); end >= 0;
         end = m_pendingErr.indexOf('\n', start)) {
        const QString line =
            QString::fromUtf8(m_pendingErr.constData() + start, end - start).trimmed();
        start = end + 1;
        if (!line.isEmpty()) {
            Q_EMIT log(line);
        }
    }
    m_pendingErr.remove(0, start);
}

} // namespace ppucconfig::app
