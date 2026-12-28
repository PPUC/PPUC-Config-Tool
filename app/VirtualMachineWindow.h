#pragma once

#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "bus/BusProtocol.h"
#include "model/Game.h"
#include "sim/FrameDecode.h"
#include "sim/MachineState.h"
#include "validate/Validation.h"

class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QTimer;

namespace ppucconfig::app {

class BusSession;
class SimulatorSession;
class LivePlayfield;
class LiveWiring;
class LiveTimeline;

// The machine running on io-boards' board simulator, without a cabinet: the game (a ROM, a Lua
// game, or a bench test) on ppuc-pinmame, its boards simulated with their real firmware. Three
// views of the same run, as tabs: the playfield with what is lit, closed and firing; the wiring
// diagram with the same, wire by wire; and a timeline of what followed from what. A selection is
// one component in all three. A switch is pressed by clicking it (held with Shift or the context
// menu). What the run finds goes to the Issues list.
class VirtualMachineWindow : public QWidget {
    Q_OBJECT

public:
    // `exportVariant` writes a variant's game folder for ppuc-pinmame and returns it, or nothing
    // with what went wrong.
    using ExportVariant
        = std::function<std::optional<QString>(const std::string& variantId, QString* error)>;

    VirtualMachineWindow(std::function<const model::Game*()> game, ExportVariant exportVariant,
        QWidget* parent = nullptr);
    ~VirtualMachineWindow() override;

    // The project changed: the variants, the pictures, the wiring.
    void refresh();
    // The variant chosen to run: its playfield, its devices and its wiring in every view.
    void setVariant(const std::string& variantId);
    void start();
    void stop();
    [[nodiscard]] bool running() const;
    // What the run found so far, for the Issues list.
    [[nodiscard]] const std::vector<validate::Issue>& issues() const { return m_issues; }

    // The one selection of all three views: a component, and the event chosen in the timeline.
    void select(const std::string& componentId, uint64_t seq = 0);
    [[nodiscard]] const std::string& selected() const { return m_selected; }
    [[nodiscard]] uint64_t selectedEvent() const { return m_selectedEvent; }
    // A click on a switch: closed for a moment, or held until clicked again. In the bench, a
    // click on a coil pulses it and one on a lamp switches it.
    void press(const std::string& componentId, bool hold);
    // The bench (Mode::Bench) runs ppuc-bus on the simulator, as the Boards window does at the
    // cabinet: true once it configured the boards.
    [[nodiscard]] bool benchReady() const { return m_benchReady; }
    [[nodiscard]] const bus::Bench& bench() const { return m_bench; }
    [[nodiscard]] QComboBox* benchTestBox() const { return m_benchTest; }

    // A line ppuc-bus wrote: to the log, and when it could not configure the boards, to the
    // findings.
    void hostSaid(const QString& line);

    // Paused: the bench's coil or lamp test stops stepping and the timeline holds still; the
    // run and its recording go on (a game keeps playing, the boards keep their outputs, and
    // ppuc-bus still ends a coil's pulse by itself).
    void setPaused(bool paused);
    [[nodiscard]] bool paused() const { return m_paused; }

    // What the views show: the machine now, or at a time of the run the timeline's cursor went
    // back to (from the recorded changes). Empty: live.
    void setTimeCursor(std::optional<double> t);
    [[nodiscard]] std::optional<double> timeCursor() const { return m_at; }
    // Whether a component is closed, on or lit, and an LED's colour, at the time the views show.
    [[nodiscard]] bool active(const std::string& componentId) const;
    [[nodiscard]] std::string ledColour(const std::string& componentId) const;
    // The window of time the bus activity is summed up for, chosen on the timeline's ruler.
    void setTimeWindow(std::optional<std::pair<double, double>> window);
    [[nodiscard]] std::optional<std::pair<double, double>> timeWindow() const { return m_span; }
    [[nodiscard]] sim::BusSummary busSummary() const;
    // A frame on the bus chosen in the timeline, by its start and sender; the details say what
    // it is.
    void selectFrame(double start, int board);
    // While paused or after a run: to the next frame on the bus (`cycle` false), or to the
    // host's next output frame, the start of the next cycle of the host and every board. The
    // frame is chosen and the views show the machine at its end.
    void step(bool cycle);
    [[nodiscard]] const sim::Frame* selectedFrame() const;
    [[nodiscard]] std::optional<std::size_t> selectedFrameIndex() const;
    // A frame of the run in words, with the project's names (sim::describeFrame()).
    [[nodiscard]] sim::FrameText frameText(std::size_t index) const;

    // The project, with its variants.
    [[nodiscard]] const model::Game* project() const { return m_game(); }
    // The machine as the chosen variant runs it (runtime::resolveVariant()): what the views show.
    [[nodiscard]] const model::Game* game() const { return m_resolved.get(); }
    [[nodiscard]] std::string variant() const;
    [[nodiscard]] const sim::LiveMap* map() const { return m_map.get(); }
    [[nodiscard]] const sim::MachineState& state() const;
    [[nodiscard]] SimulatorSession* session() const { return m_session; }
    // Where each run writes its log, a folder per run: the user's application data, under
    // logs/virtual-machine/. The newest runs are kept.
    [[nodiscard]] static QString logsFolder();
    static constexpr int kRunLogsKept = 20;
    [[nodiscard]] QTabWidget* tabs() const { return m_tabs; }
    [[nodiscard]] QComboBox* modeBox() const { return m_mode; }
    [[nodiscard]] QComboBox* variantBox() const { return m_variant; }

    // The timeline as it is shown, for tests: from when, how many seconds a pixel, whether it
    // follows the run, and its tracks top to bottom with where they are drawn.
    struct TimelineTrack {
        QString label;
        std::string componentId;
        bool header = false;
        int y = 0;
    };
    struct TimelineView {
        double begin = 0;
        double secondsPerPixel = 0;
        bool following = false;
        int namesWidth = 0;
        std::vector<TimelineTrack> tracks;
    };
    [[nodiscard]] TimelineView timelineView() const;
    // The wiring as it is shown, for tests: whether a component is in the drawing, how it is lit
    // (invalid when it is not live), and how fresh its flash after a change is (0 none, 1 new).
    [[nodiscard]] bool wiringShows(const std::string& componentId) const;
    [[nodiscard]] QColor wiringLight(const std::string& componentId) const;
    [[nodiscard]] double wiringFlash(const std::string& componentId) const;
    // The program on the bus as the host: ppuc-bus in the bench, ppuc-pinmame for a game.
    [[nodiscard]] QString hostName() const { return m_host; }
    [[nodiscard]] QWidget* timelineCanvas() const;

    // The mode: a bench test of the machine, a Lua game, or the original ROM.
    enum class Mode { Bench, Lua, Rom };

Q_SIGNALS:
    void openRequested(const std::string& id);
    void issuesChanged();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void fillVariants();
    // The chosen variant's machine, its map and the views, after the variant or the project
    // changed.
    void useVariant();
    void stateChanged();
    void updateDetails();
    void updateControls();
    void startBench(const QString& gameFolder);
    void benchStep();
    void updateTime();
    // The boards' configuration acknowledgements on the bus so far.
    [[nodiscard]] int configAcks() const;

    std::function<const model::Game*()> m_game;
    ExportVariant m_export;
    std::unique_ptr<model::Game> m_resolved;
    std::unique_ptr<sim::LiveMap> m_map;
    SimulatorSession* m_session = nullptr;
    std::vector<validate::Issue> m_issues;
    std::string m_selected;
    uint64_t m_selectedEvent = 0;
    // Switches held by the user, by number.
    std::vector<int> m_held;
    // The coin door's switch: closed as soon as a board serves it, as in a cabinet, where the
    // boards' high power needs it (a bench test of coils too). Open it with Hold.
    int m_doorSwitch = 0;
    bool m_doorClosed = false;
    // The bench: ppuc-bus on the simulator's bus, and the test stepping through it.
    BusSession* m_bus = nullptr;
    QTimer* m_busWait = nullptr;
    QTimer* m_benchTimer = nullptr;
    QString m_benchFolder;
    bool m_benchReady = false;
    bus::Bench m_bench;
    std::size_t m_benchIndex = 0;
    int m_benchLamp = -1;
    std::vector<int> m_lampsOn;
    // The GI strings the bench has switched off; they are on when it starts.
    std::set<int> m_giOff;
    QString m_host = QStringLiteral("ppuc-pinmame");
    bool m_paused = false;
    // Breakpoints: changes after this time of the run pause it.
    double m_breakArmedAt = 0;
    void checkBreakpoints();
    // What ppuc-bus said when it could not configure the boards, for the findings; and whether
    // Stop came while it was still configuring them (then that is why).
    std::vector<std::string> m_hostFailure;
    bool m_stoppedConfiguring = false;
    std::optional<double> m_at;
    std::optional<std::pair<double, double>> m_span;
    std::optional<std::pair<double, int>> m_frame;

    QComboBox* m_mode = nullptr;
    QComboBox* m_variant = nullptr;
    QComboBox* m_benchTest = nullptr;
    QPushButton* m_startStop = nullptr;
    QPushButton* m_pause = nullptr;
    QPushButton* m_stepFrame = nullptr;
    QPushButton* m_stepCycle = nullptr;
    void updateStepper();
    QLabel* m_time = nullptr;
    QPushButton* m_live = nullptr;
    QPushButton* m_logFolder = nullptr;
    QLabel* m_status = nullptr;
    QTabWidget* m_tabs = nullptr;
    LivePlayfield* m_playfield = nullptr;
    LiveWiring* m_wiring = nullptr;
    LiveTimeline* m_timeline = nullptr;
    QLabel* m_details = nullptr;
    QPushButton* m_hold = nullptr;
    QPushButton* m_open = nullptr;
    QListWidget* m_findings = nullptr;
    QPlainTextEdit* m_log = nullptr;
};

} // namespace ppucconfig::app
