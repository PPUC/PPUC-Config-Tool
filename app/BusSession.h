#pragma once

#include <QObject>
#include <QProcess>
#include <QString>

#include <cstdint>
#include <string_view>
#include <vector>

#include "bus/BusProtocol.h"

namespace ppucconfig::app {

// ppuc's ppuc-bus, run for one serial port (or the board simulator's "sim:<socket>"): the only
// code in the tool that talks to the boards (docs/BOARDS.md). Commands go to its stdin as JSON
// lines, each with an id; what it answers comes back as events. Closing its stdin turns every
// output off, so a tool that goes away leaves no coil on.
class BusSession : public QObject {
    Q_OBJECT

public:
    explicit BusSession(QObject* parent = nullptr);
    ~BusSession() override;

    // Starts ppuc-bus on `port`. False, with what is wrong, when it cannot start; whether the
    // port opens is told by ready() or finished().
    bool start(const QString& program, const QString& port, QString* error);
    // Ends it: quit, stdin closed, then terminated if it does not end by itself.
    void stop();
    [[nodiscard]] bool running() const;
    // ppuc-bus said "ready": the port is open.
    [[nodiscard]] bool isReady() const { return m_ready; }
    [[nodiscard]] const QString& port() const { return m_port; }

    // Sends a command; its id, which every event it causes carries. 0 when not running.
    int64_t send(std::string_view cmd, const std::vector<bus::Argument>& args = {});
    // A command still waiting for its "done" or "error".
    [[nodiscard]] bool busy() const { return !m_pending.empty(); }

Q_SIGNALS:
    void ready();
    // Every event, as it comes.
    void busEvent(const ppucconfig::bus::Event& event);
    // A command ended: ok with "done", not with "error" (and its message).
    void commandDone(qint64 id, bool ok, const QString& message);
    // A line of libppuc's log, or a line that was no event.
    void log(const QString& line);
    // ppuc-bus ended, by stop() or by itself (with why).
    void finished(const QString& why);

private:
    void readEvents();
    void readLog();

    QProcess* m_process = nullptr;
    QString m_port;
    QByteArray m_pendingOut;
    QByteArray m_pendingErr;
    int64_t m_nextId = 1;
    std::vector<int64_t> m_pending;
    bool m_ready = false;
    bool m_stopping = false;
};

} // namespace ppucconfig::app
