#pragma once

#include <QWidget>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "bus/BoardComparison.h"
#include "bus/BusProtocol.h"
#include "model/Game.h"
#include "validate/Validation.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTemporaryDir;
class QTimer;

namespace ppucconfig::app {

class BusSession;
class SimulatorSession;

// The IO boards on the bus, through a USB-RS485 adapter or on io-boards' board simulator
// (docs/BOARDS.md): which boards answer and what they run, their firmware updated, their
// switches, coils, lamps and LEDs tried out, and the boards found against the project's. All of
// it through ppuc's ppuc-bus (BusSession), the same code at the cabinet and on the simulator.
class BoardsWindow : public QWidget {
    Q_OBJECT

public:
    // `exportGameFolder` writes the project's game folder (the default variant) and returns it,
    // or nothing with what went wrong; the bench and the simulator run it.
    using ExportGameFolder = std::function<std::optional<QString>(QString* error)>;

    BoardsWindow(std::function<const model::Game*()> game, ExportGameFolder exportGameFolder,
                 QWidget* parent = nullptr);
    ~BoardsWindow() override;

    // The project changed (or another one is active): the comparison is made again.
    void refresh();

    // The connection. `port` is a serial port, or kSimulatorPort for the board simulator.
    static constexpr const char* kSimulatorPort = "sim";
    void setPort(const QString& port);
    [[nodiscard]] QString port() const;
    void connectBus();
    void disconnectBus();
    // ppuc-bus runs and its port is open.
    [[nodiscard]] bool isConnected() const;
    // A command is still running (a scan, an update, the bench starting).
    [[nodiscard]] bool isBusy() const;

    // Boards.
    void scan();
    void queryDiagnostics(int board);
    [[nodiscard]] const std::vector<bus::BoardReport>& boards() const { return m_boards; }
    [[nodiscard]] const std::map<int, bus::BoardStats>& stats() const { return m_stats; }
    [[nodiscard]] const std::map<int, bus::BoardDiagnostics>& diagnostics() const
    {
        return m_diagnostics;
    }

    // Firmware: the images of a folder (ppuc's, by default) or one file.
    void setFirmwareFolder(const QString& folder);
    void setFirmwareImage(const QString& file);
    void planUpdate();
    // One board after the other; each is checked again by ppuc-bus before its transfer.
    void updateBoards(const std::vector<int>& boards);
    void updateAll();
    [[nodiscard]] const std::map<int, bus::PlanEntry>& plan() const { return m_plan; }
    // Per board: what the last update did ("" while none ran, "ok", or the error).
    [[nodiscard]] const std::map<int, QString>& updateResults() const { return m_updateResults; }
    [[nodiscard]] const std::map<int, QString>& versionsAfterUpdate() const
    {
        return m_backVersion;
    }

    // The bench.
    void startBench();
    void stopBench();
    [[nodiscard]] bool benchRunning() const { return m_benchRunning; }
    [[nodiscard]] const bus::Bench& bench() const { return m_bench; }
    [[nodiscard]] const std::map<int, bool>& switchStates() const { return m_switchStates; }
    void pulseCoil(int number, int pulseMs = 0);
    void setLamp(int number, bool on);
    void setLampColor(int number, std::optional<uint32_t> rgb);
    void setGi(int string, int level);
    void allOff();

    // The boards found against the project's; its issues go to the Issues list.
    [[nodiscard]] const bus::Comparison& comparison() const { return m_comparison; }
    [[nodiscard]] const std::vector<validate::Issue>& issues() const { return m_comparison.issues; }

    // For tests: the simulator the window runs, and the messages it showed.
    [[nodiscard]] SimulatorSession* simulator() const { return m_simulator; }
    [[nodiscard]] QString log() const;
    [[nodiscard]] QString lastError() const { return m_lastError; }

Q_SIGNALS:
    void issuesChanged();
    // A board's component, to be shown in the main window.
    void openRequested(const std::string& componentId);
    // Connected, disconnected, a command began or ended.
    void stateChanged();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QWidget* makeBoardsTab();
    QWidget* makeFirmwareTab();
    QWidget* makeBenchTab();
    QWidget* makeCompareTab();
    void fillPorts();
    void startBusTool(const QString& port);
    void onEvent(const bus::Event& event);
    void onCommandDone(qint64 id, bool ok, const QString& message);
    void onFinished(const QString& why);
    std::vector<bus::Argument> firmwareArguments() const;
    void updateNext();
    void compare();
    void showBoards();
    void showPlan();
    void showBench();
    void showCompare();
    void updateControls();
    void say(const QString& line);
    void fail(const QString& message);

    std::function<const model::Game*()> m_game;
    ExportGameFolder m_export;
    BusSession* m_session = nullptr;
    SimulatorSession* m_simulator = nullptr;
    QTimer* m_simulatorWait = nullptr;
    std::unique_ptr<QTemporaryDir> m_simulatorFolder;
    QString m_gameFolder;

    std::vector<bus::BoardReport> m_boards;
    std::map<int, bus::BoardStats> m_stats;
    std::map<int, bus::BoardDiagnostics> m_diagnostics;
    std::map<int, bus::PlanEntry> m_plan;
    std::map<int, int> m_progress;
    std::map<int, QString> m_updateResults;
    std::map<int, QString> m_backVersion;
    std::vector<int> m_updateQueue;
    int m_updating = -1;
    qint64 m_updateId = 0;
    qint64 m_scanId = 0;
    qint64 m_benchId = 0;
    qint64 m_closeId = 0;
    bool m_benchRunning = false;
    bus::Bench m_bench;
    std::map<int, bool> m_switchStates;
    std::map<int, bool> m_coilsOn;
    bus::Comparison m_comparison;
    QString m_lastError;

    QComboBox* m_port = nullptr;
    QPushButton* m_connect = nullptr;
    QLabel* m_status = nullptr;
    QTabWidget* m_tabs = nullptr;
    QTableWidget* m_boardTable = nullptr;
    QPushButton* m_scan = nullptr;
    QPushButton* m_diagnose = nullptr;
    QPlainTextEdit* m_details = nullptr;
    QRadioButton* m_fromFolder = nullptr;
    QRadioButton* m_fromFile = nullptr;
    QLineEdit* m_folder = nullptr;
    QLineEdit* m_file = nullptr;
    QCheckBox* m_allowDowngrade = nullptr;
    QCheckBox* m_allowDev = nullptr;
    QCheckBox* m_allowUnvalidated = nullptr;
    QPushButton* m_check = nullptr;
    QPushButton* m_updateSelected = nullptr;
    QPushButton* m_updateAll = nullptr;
    QLabel* m_powerWarning = nullptr;
    QTableWidget* m_planTable = nullptr;
    QPushButton* m_benchButton = nullptr;
    QPushButton* m_allOff = nullptr;
    QTableWidget* m_switchTable = nullptr;
    QTableWidget* m_coilTable = nullptr;
    QTableWidget* m_lampTable = nullptr;
    QSpinBox* m_giString = nullptr;
    QSpinBox* m_giLevel = nullptr;
    QTableWidget* m_compareTable = nullptr;
    QPlainTextEdit* m_log = nullptr;
};

} // namespace ppucconfig::app
