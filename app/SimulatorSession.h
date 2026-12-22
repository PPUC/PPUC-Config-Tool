#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

#include <memory>
#include <string_view>

#include "io/Gzip.h"
#include "sim/MachineState.h"

class QFile;
namespace ppucconfig::app { class UnixStream; }
class QTemporaryDir;
class QTimer;

namespace ppucconfig::app {

// A run of the machine on io-boards' board simulator: ppuc-io-sim with the game folder's
// io-boards.yaml, then ppuc-pinmame on it (its serial port "sim:<socket>", libppuc's simulator
// transport). The simulator's state API is read into one MachineState, which the Virtual
// Machine's views draw; switches go to the simulator by number.
class SimulatorSession : public QObject {
    Q_OBJECT

public:
    explicit SimulatorSession(QObject* parent = nullptr);
    ~SimulatorSession() override;

    // Starts the simulator for a game folder, and ppuc-pinmame with its arguments once the
    // simulator listens (`ppucArguments` without the serial port; "-s sim:<socket>" is added).
    // An empty ppuc-pinmame runs the boards alone. False, with what is wrong, when it cannot.
    bool start(const QString& simulator, const QString& gameFolder, const QString& ppucPinmame,
        const QStringList& ppucArguments, QString* error);
    void stop();
    [[nodiscard]] bool running() const;
    // The serial port libppuc reaches the simulator by ("sim:<socket>"), and whether the bus
    // socket is there yet; empty before start().
    [[nodiscard]] QString busPort() const;
    [[nodiscard]] bool listening() const;
    // The simulator's process id while it runs, 0 when none (for tests).
    [[nodiscard]] qint64 simulatorPid() const;

    // Where the next run writes its log, a folder of its own: what ppuc-pinmame wrote
    // (ppuc-pinmame.log), what the simulator wrote (ppuc-io-sim.log), and every line of the
    // simulator's state API (events.jsonl.gz, gzip-compressed). Empty: no log.
    void setLogFolder(const QString& folder) { m_logFolder = folder; }
    // A line of the program on the bus that is not ppuc-pinmame (ppuc-bus, which the Virtual
    // Machine's bench runs), for its log: ppuc-bus.log when no ppuc-pinmame was started.
    void logHost(const QString& line);
    [[nodiscard]] const QString& logFolder() const { return m_logFolder; }

    // Whether the simulator tells every frame on the bus wire (its `frame` events): on by
    // default, from the run's start, so the timeline's bus lanes have the configuration too.
    void showFrames(bool on);
    [[nodiscard]] bool framesShown() const { return m_frames; }

    // A switch by its number: closed or open, or closed for some milliseconds.
    void setSwitch(int number, bool closed);
    void pulseSwitch(int number, int ms);

    [[nodiscard]] const sim::MachineState& state() const { return m_state; }
    // A line of the state API as if the simulator had sent it, for tests and replays; the views
    // are told at once.
    void feed(std::string_view line);

Q_SIGNALS:
    // The state changed; sent at most about 30 times a second.
    void stateChanged();
    // A line ppuc-pinmame or the simulator wrote, for the log.
    void output(const QString& line);
    // The run ended: by Stop, or a program ended by itself (with why).
    void finished(const QString& why);

private:
    void connectState();
    void readState();
    void send(const QString& json);
    void readProcess(QProcess* process, const QString& prefix);
    void openLogs();
    void closeLogs();
    static void writeLine(QFile* file, QByteArrayView line);

    sim::MachineState m_state;
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_socket;
    QString m_ppuc;
    QStringList m_ppucArguments;
    QProcess* m_simulator = nullptr;
    QProcess* m_game = nullptr;
    UnixStream* m_stateSocket = nullptr;
    QTimer* m_connectTimer = nullptr;
    QTimer* m_notifyTimer = nullptr;
    QByteArray m_pending;
    bool m_dirty = false;
    bool m_stopping = false;
    bool m_frames = true;
    int m_connectTries = 0;
    QString m_logFolder;
    std::unique_ptr<QFile> m_simulatorLog;
    std::unique_ptr<QFile> m_gameLog;
    // Compressed: a long run writes some 10 MB of events a minute.
    std::unique_ptr<io::GzipWriter> m_eventLog;
};

} // namespace ppucconfig::app
