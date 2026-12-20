// The Boards window (app/BoardsWindow.h, docs/BOARDS.md) on io-boards' board simulator, through
// ppuc's ppuc-bus: the path a cabinet takes, without the cabinet. A test program of its own,
// apart from WidgetTests.cpp, because it needs two programs from beside this repository:
//
//   PPUC_CONFIG_BUS  ppuc-bus (default: ../ppuc/ppuc/ppuc-bus, ppuc's package)
//   PPUC_IO_SIM      the folder with ppuc-io-sim (default: ../ppuc/ppuc/sim, then
//                    ../io-boards/sim/bin)
//
// Without them every test says it is skipped.

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <set>

#ifdef Q_OS_UNIX
#include <signal.h>
#endif
#include <string>

#include "BoardsWindow.h"
#include "MainWindow.h"
#include "VirtualMachineWindow.h"
#include "Run.h"
#include "SimulatorSession.h"
#include "Translations.h"
#include "model/Game.h"
#include "io/Utf8Path.h"
#include "project/VariantExport.h"
#include "runtime/GameFolderImport.h"
#include "runtime/Variants.h"
#include "sim/MachineState.h"

using namespace ppucconfig;

namespace {

int g_failures = 0;

void expect(bool condition, const std::string& what)
{
    if (!condition) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

bool waitFor(const std::function<bool()>& done, int ms)
{
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return done();
}

QString stackDir()
{
    return QFileInfo(QStringLiteral(PPUC_CONFIG_SOURCE_DIR "/..")).absoluteFilePath();
}

QString busTool()
{
    const QString chosen = qEnvironmentVariable("PPUC_CONFIG_BUS");
    const QString path =
        chosen.isEmpty() ? stackDir() + QStringLiteral("/ppuc/ppuc/ppuc-bus") : chosen;
    return QFileInfo(path).isExecutable() ? path : QString();
}

QString simulator()
{
    QStringList folders;
    if (const QString chosen = qEnvironmentVariable("PPUC_IO_SIM"); !chosen.isEmpty()) {
        folders << chosen;
    }
    folders << stackDir() + QStringLiteral("/ppuc/ppuc/sim")
            << stackDir() + QStringLiteral("/io-boards/sim/bin");
    for (const QString& folder : folders) {
        const QString path = folder + QStringLiteral("/ppuc-io-sim");
        if (QFileInfo(path).isExecutable()) {
            return path;
        }
    }
    return {};
}

// An RP2040 UF2 image of 20 blocks; its content does not matter to the simulator.
void writeUf2(const QString& path)
{
    QByteArray out;
    const auto le32 = [&out](uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            out.append(static_cast<char>((v >> (8 * i)) & 0xff));
        }
    };
    for (uint32_t n = 0; n < 20; ++n) {
        le32(0x0A324655);
        le32(0x9E5D5157);
        le32(0x2000);
        le32(0x10000000 + n * 256);
        le32(256);
        le32(n);
        le32(20);
        le32(0xE48BFF56);
        for (int i = 0; i < 476; ++i) {
            out.append(static_cast<char>(i < 256 ? (i * 7 + static_cast<int>(n)) & 0xff : 0));
        }
        le32(0x0AB16F30);
    }
    QFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(out);
    }
}

bool ready()
{
    if (busTool().isEmpty() || simulator().isEmpty()) {
        std::cout << "skipped: the Boards window on the simulator (PPUC_CONFIG_BUS, PPUC_IO_SIM)\n";
        return false;
    }
    QSettings().setValue(QString::fromLatin1(app::kBusToolKey), busTool());
    QSettings().setValue(QString::fromLatin1(app::kBoardSimulatorKey), simulator());
    return true;
}

bool connectToSimulator(app::BoardsWindow& window)
{
    window.setPort(QString::fromLatin1(app::BoardsWindow::kSimulatorPort));
    window.connectBus();
    const bool connected = waitFor(
        [&] { return window.isConnected() && !window.isBusy() && !window.boards().empty(); },
        30000);
    if (!connected) {
        std::cerr << window.log().toStdString() << '\n';
    }
    return connected;
}

int answering(const app::BoardsWindow& window)
{
    int n = 0;
    for (const bus::BoardReport& r : window.boards()) {
        n += r.responded ? 1 : 0;
    }
    return n;
}

// Without a project: the simulator runs two boards, a scan finds them, the bench needs a project.
void testScanWithoutProject()
{
    app::BoardsWindow window([]() -> const model::Game* { return nullptr; },
                             [](QString*) -> std::optional<QString> { return std::nullopt; });
    expect(connectToSimulator(window), "connected to the simulator, and scanned");
    expect(answering(window) == 2, "two boards answer");
    bool io = false;
    bool opto = false;
    for (const bus::BoardReport& r : window.boards()) {
        io = io || (r.board == 1 && r.type == "IO_16_8_1" && !r.firmware.empty() && r.validated);
        opto = opto || (r.board == 2 && r.type == "Opto_16");
    }
    expect(io && opto, "with their types and firmware");
    expect(waitFor([&] { return window.stats().size() == 2; }, 5000),
           "their counters and gate after the scan");
    window.queryDiagnostics(1);
    expect(waitFor([&] { return window.diagnostics().count(1) == 1; }, 5000) &&
               window.diagnostics().at(1).responded && !window.diagnostics().at(1).fields.empty(),
           "board 1's diagnostics, named");
    auto* bench = window.findChild<QWidget*>(QStringLiteral("benchButton"));
    expect(bench && !bench->isEnabled(), "no bench without a project");
    expect(window.comparison().rows.empty() && window.issues().empty(),
           "nothing to compare without a project");
    window.disconnectBus();
    expect(!window.isConnected() && !window.simulator()->running(),
           "disconnected, simulator ended");
}

void testFirmwareUpdate()
{
    QTemporaryDir firmware;
    writeUf2(firmware.filePath(QStringLiteral("IO_16_8_1-99.0.0.uf2")));
    QTemporaryDir other;
    writeUf2(other.filePath(QStringLiteral("IO_16_8_1-0.0.1.uf2")));
    writeUf2(other.filePath(QStringLiteral("firmware.uf2")));

    app::BoardsWindow window([]() -> const model::Game* { return nullptr; },
                             [](QString*) -> std::optional<QString> { return std::nullopt; });
    expect(connectToSimulator(window), "connected for the update");
    window.setFirmwareFolder(firmware.path());
    window.planUpdate();
    expect(waitFor([&] { return !window.isBusy() && window.plan().size() == 2; }, 10000),
           "a plan for both boards");
    expect(window.plan().count(1) && window.plan().at(1).decision == "update" &&
               window.plan().at(1).to == "99.0.0",
           "the IO_16_8_1 gets the newer image");
    expect(window.plan().count(2) && window.plan().at(2).decision == "noImage",
           "no image for the Opto_16");

    // One file, older than what the board runs: only with the box ticked.
    window.setFirmwareImage(other.filePath(QStringLiteral("IO_16_8_1-0.0.1.uf2")));
    window.planUpdate();
    expect(waitFor([&] { return !window.isBusy() && window.plan().count(1); }, 10000) &&
               window.plan().at(1).decision == "boardNewer",
           "an older image is not given without asking");
    window.findChild<QCheckBox*>(QStringLiteral("allowDowngrade"))->setChecked(true);
    expect(waitFor([&] {
               return !window.isBusy() && window.plan().count(1) &&
                      window.plan().at(1).decision == "update";
           },
                   10000),
           "with 'Allow older firmware' it would be");
    window.findChild<QCheckBox*>(QStringLiteral("allowDowngrade"))->setChecked(false);
    waitFor([&] { return !window.isBusy(); }, 10000);

    // A name that says nothing is refused before ppuc-bus is asked.
    window.setFirmwareImage(other.filePath(QStringLiteral("firmware.uf2")));
    window.planUpdate();
    expect(window.lastError().contains(QStringLiteral("firmware.uf2")), "a file without type");

    window.setFirmwareFolder(firmware.path());
    window.planUpdate();
    waitFor([&] { return !window.isBusy() && window.plan().size() == 2; }, 10000);
    window.updateAll();
    expect(waitFor([&] { return !window.isBusy() && window.updateResults().count(1); }, 90000),
           "the update ran");
    expect(window.updateResults().count(1) && window.updateResults().at(1) == QLatin1String("ok"),
           "board 1 took the image");
    expect(window.updateResults().count(2) == 0, "board 2 was left alone");
    expect(window.versionsAfterUpdate().count(1) == 1, "board 1 came back");
    expect(window.log().contains(QStringLiteral("firmware update")),
           "saying it started for a firmware update");
    window.disconnectBus();
}

model::Game minimalGame()
{
    runtime::ImportResult imported = runtime::importGameFolder(
        std::filesystem::path(PPUC_CONFIG_FIXTURES_DIR) / "minimal-game");
    return std::move(*imported.game);
}

// With a project: its boards on the simulator, compared, and the bench.
void testBenchAndCompare()
{
    model::Game game = minimalGame();
    QTemporaryDir folder;
    // The game folder the bench and the simulator run, written as the main window writes it.
    const auto exportGame = [&game, &folder](QString* error) -> std::optional<QString> {
        const model::Component* variant = runtime::defaultVariant(game);
        const project::ExportResult exported = project::exportVariant(
            game, variant ? variant->id : std::string(),
            io::pathFromUtf8(folder.path().toStdString()), std::nullopt);
        if (!exported.ok) {
            *error = QString::fromStdString(exported.error);
            return std::nullopt;
        }
        return folder.path();
    };
    app::BoardsWindow window([&game]() -> const model::Game* { return &game; },
                             exportGame);
    expect(connectToSimulator(window), "connected with the project");
    expect(answering(window) == 2, "boards 1 and 2 answer; the virtual board 6 does not");
    const bus::Comparison& c = window.comparison();
    expect(c.rows.size() == 3, "three boards compared");
    expect(c.issues.empty(), "the boards are the project's");

    // A project that says board 1 is an Opto_16.
    for (const model::Component* board : game.ofKind(model::ComponentKind::Board)) {
        if (model::intField(board->fields, "number") == 1) {
            game.find(board->id)->fields.set("type", value::Value::string("Opto_16"));
        }
    }
    window.refresh();
    expect(window.issues().size() == 1 &&
               window.issues()[0].message.find("Opto_16") != std::string::npos,
           "the type the project gives differs from the board's");
    game = minimalGame();
    window.refresh();
    expect(window.issues().empty(), "and is the same again");

    window.startBench();
    expect(waitFor([&] { return window.benchRunning() && !window.isBusy(); }, 30000),
           "the bench configured the boards");
    expect(window.bench().coils.size() >= 2 && window.bench().switches.size() >= 4,
           "the project's coils and switches");
    int knockerPulse = 0;
    for (const bus::BenchDevice& coil : window.bench().coils) {
        knockerPulse = coil.number == 7 ? coil.pulseMs : knockerPulse;
    }
    expect(knockerPulse == 30, "the knocker's pulse is its maxPulseTime");

    // A switch closed on the simulated board reaches the window; the coin door closed lets
    // the boards drive coils.
    app::SimulatorSession* sim = window.simulator();
    sim->setSwitch(13, true);
    sim->setSwitch(22, true);
    expect(waitFor([&] { return window.switchStates().count(13) && window.switchStates().at(13); },
                   5000),
           "switch 13 closed on the board shows as closed");
    sim->setSwitch(13, false);
    expect(waitFor([&] { return window.switchStates().count(13) && !window.switchStates().at(13); },
                   5000),
           "and open again");

    const std::size_t mark = sim->state().journal().empty() ? 0 : sim->state().journal().back().seq;
    window.pulseCoil(7, 1000);
    const auto knockerFired = [&] {
        for (const sim::Event& e : sim->state().journal()) {
            if (e.seq > mark && e.kind == sim::Event::Kind::Output && e.board == 1 && e.pin == 19 &&
                e.on) {
                return true;
            }
        }
        return false;
    };
    expect(waitFor(knockerFired, 3000), "the board drove the knocker's pin");
    expect(window.log().contains(QStringLiteral("30 ms")), "for 30 ms, not the 1000 asked");
    expect(waitFor([&] { return !sim->state().outputOn(1, 19); }, 3000), "and let go of it");

    window.stopBench();
    expect(waitFor([&] { return !window.benchRunning() && !window.isBusy(); }, 10000),
           "the bench stopped");
    window.scan();
    expect(waitFor([&] { return !window.isBusy() && answering(window) == 2; }, 10000),
           "a scan after the bench");
    window.disconnectBus();
}

// The main window: Run -> Boards, and what the window finds in the Issues list.
void testMainWindow()
{
    app::MainWindow main;
    expect(main.openPath(QStringLiteral(PPUC_CONFIG_FIXTURES_DIR "/minimal-game")),
           "the main window opens the minimal game");
    bool found = false;
    for (QAction* action : main.menuBar()->actions()) {
        if (action->menu()) {
            for (QAction* item : action->menu()->actions()) {
                found = found || item->text().contains(QStringLiteral("Boards"));
            }
        }
    }
    expect(found, "Run has Boards...");
    main.showBoards();
    auto* window = main.findChild<app::BoardsWindow*>(QStringLiteral("boards"));
    expect(window != nullptr, "the Boards window");
    if (!window) {
        return;
    }
    expect(connectToSimulator(*window), "the main window's Boards window connects");
    expect(window->comparison().rows.size() == 3, "it compares the open project");
    window->close();
    expect(!window->isConnected(), "closing it disconnects");
}

// The processes a pid has started, by `pgrep -P`.
std::vector<qint64> childrenOf(qint64 pid)
{
    std::vector<qint64> children;
    QProcess pgrep;
    pgrep.start(QStringLiteral("pgrep"), {QStringLiteral("-P"), QString::number(pid)});
    pgrep.waitForFinished(3000);
    for (const QByteArray& line : pgrep.readAllStandardOutput().split('\n')) {
        if (!line.trimmed().isEmpty()) {
            children.push_back(line.trimmed().toLongLong());
        }
    }
    return children;
}

bool alive(qint64 pid)
{
#ifdef Q_OS_UNIX
    return ::kill(static_cast<pid_t>(pid), 0) == 0;
#else
    (void)pid;
    return false;
#endif
}

// A session going away leaves no simulator behind, nor any of its board processes.
void testSimulatorSessionLeavesNothing()
{
    auto session = std::make_unique<app::SimulatorSession>();
    QString error;
    expect(session->start(simulator(), QStringLiteral(PPUC_CONFIG_FIXTURES_DIR "/minimal-game"),
                          QString(), {}, &error),
           "the simulator starts: " + error.toStdString());
    expect(waitFor([&] { return session->listening(); }, 5000), "it listens");
    const qint64 pid = session->simulatorPid();
    std::vector<qint64> all = childrenOf(pid);
    expect(pid > 0 && !all.empty(), "it runs its boards as processes of their own");
    all.push_back(pid);
    session.reset();
    const bool gone = waitFor(
        [&] {
            return std::none_of(all.begin(), all.end(), [](qint64 p) { return alive(p); });
        },
        3000);
    expect(gone, "gone with the session: the simulator and every board process");
    for (const qint64 p : all) {
        if (alive(p)) {
#ifdef Q_OS_UNIX
            ::kill(static_cast<pid_t>(p), SIGKILL);
#endif
        }
    }
}

// The Virtual Machine's bench: ppuc-bus on the simulator instead of ppuc-pinmame's tests.
void testVirtualMachineBench()
{
    app::MainWindow main;
    expect(main.openPath(QStringLiteral(PPUC_CONFIG_FIXTURES_DIR "/minimal-game")),
           "the main window opens the minimal game");
    main.showVirtualMachine();
    auto* vm = main.findChild<app::VirtualMachineWindow*>(QStringLiteral("virtualMachine"));
    expect(vm != nullptr, "the virtual machine");
    if (!vm) {
        return;
    }
    vm->modeBox()->setCurrentIndex(
        vm->modeBox()->findData(static_cast<int>(app::VirtualMachineWindow::Mode::Bench)));
    vm->benchTestBox()->setCurrentIndex(vm->benchTestBox()->findData(QStringLiteral("hand")));
    expect(vm->variantBox()->count() > 0, "a variant to run");
    vm->start();
    const auto fail = [&] { std::cerr << vm->findChild<QWidget*>(QStringLiteral("log"))
                                             ->property("plainText").toString().toStdString(); };
    if (!waitFor([&] { return vm->benchReady(); }, 30000)) {
        fail();
        expect(false, "the bench configured the simulated boards through ppuc-bus");
        return;
    }
    expect(vm->state().bus().host, "ppuc-bus is the host on the simulator's bus");
    auto* status = vm->findChild<QLabel*>(QStringLiteral("status"));
    expect(waitFor([&] {
        return status && status->text().contains(QLatin1String("ppuc-bus on the bus"));
    }, 3000),
           "the status line names ppuc-bus as the host, not ppuc-pinmame");
    expect(waitFor([&] { return vm->state().closedSwitches().count(22) == 1; }, 5000),
           "the coin door closed, as for every run");

    // A click on the knocker (coil 7, board 1, GPIO 19) pulses it.
    std::string knocker;
    for (const model::Component* c : vm->game()->ofKind(model::ComponentKind::Output)) {
        knocker = model::intField(c->fields, "number") == 7 ? c->id : knocker;
    }
    expect(!knocker.empty(), "the knocker's component");
    const auto firedSince = [&](uint64_t mark, int pin) {
        int n = 0;
        for (const sim::Event& e : vm->state().journal()) {
            n += e.seq > mark && e.kind == sim::Event::Kind::Output && e.board == 1 &&
                         e.pin == pin && e.on
                     ? 1
                     : 0;
        }
        return n;
    };
    uint64_t mark = vm->state().journal().empty() ? 0 : vm->state().journal().back().seq;
    vm->press(knocker, false);
    expect(waitFor([&] { return firedSince(mark, 19) > 0; }, 3000),
           "a click on the knocker pulses it on the board");
    expect(waitFor([&] { return vm->wiringFlash(knocker) > 0; }, 1000),
           "the pulsed knocker flashes in the wiring");

    // A click on the Shoot Again LED (lamp 11) lights it in the wiring's LED chain.
    std::string shootAgain;
    for (const model::Component* c : vm->game()->ofKind(model::ComponentKind::Led)) {
        shootAgain = model::intField(c->fields, "number") == 11 ? c->id : shootAgain;
    }
    expect(vm->wiringShows(shootAgain), "the wiring draws the Shoot Again LED");
    // A breakpoint on its track: a click left of its name. Its change pauses the run.
    vm->tabs()->setCurrentIndex(2);
    QApplication::processEvents();
    bool breakpoint = false;
    for (const auto& track : vm->timelineView().tracks) {
        if (!track.header && track.componentId == shootAgain && !breakpoint) {
            QWidget* timeline = vm->timelineCanvas();
            const QPointF at(5, track.y);
            QMouseEvent press(QEvent::MouseButtonPress, at, timeline->mapToGlobal(at),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(timeline, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, at, timeline->mapToGlobal(at),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(timeline, &release);
            breakpoint = true;
        }
    }
    expect(breakpoint, "the timeline has the Shoot Again track");
    expect(!vm->paused(), "not paused before the change");
    vm->press(shootAgain, false);
    expect(waitFor([&] { return vm->wiringLight(shootAgain).isValid(); }, 3000),
           "the lamp the bench switched on is lit in the wiring");
    expect(waitFor([&] { return vm->paused(); }, 3000),
           "the breakpoint on the lamp paused the run when it went on");
    // Paused, the stepper walks the recorded bus: a message, then a whole cycle.
    if (!vm->state().frames().empty()) {
        expect(waitFor([&] {
            const double at = vm->timeCursor().value_or(0);
            int hosts = 0;
            for (const sim::Frame& f : vm->state().frames()) {
                hosts += f.start > at && f.board < 0 && f.type == "output" ? 1 : 0;
            }
            return hosts >= 2;
        }, 3000), "two later cycles recorded behind the pause");
        vm->step(false);
        const std::optional<std::size_t> first = vm->selectedFrameIndex();
        expect(first.has_value(), "a step chooses the next frame");
        vm->step(false);
        const std::optional<std::size_t> second = vm->selectedFrameIndex();
        expect(first && second && *second > *first, "and the next step the one after it");
        // The host's next cycle may not be on the wire yet.
        const double after = second ? vm->state().frames()[*second].start : 0;
        expect(waitFor([&] {
            for (const sim::Frame& f : vm->state().frames()) {
                if (f.start > after && f.board < 0 && f.type == "output") {
                    return true;
                }
            }
            return false;
        }, 5000), "a later cycle recorded");
        vm->step(true);
        const std::optional<std::size_t> cycle = vm->selectedFrameIndex();
        const auto& frames = vm->state().frames();
        if (!(cycle && *cycle > *second && frames[*cycle].board < 0)) {
            fail();
            std::cerr << "step: first " << (first ? int(*first) : -1) << " second "
                      << (second ? int(*second) : -1) << " cycle " << (cycle ? int(*cycle) : -1)
                      << " of " << frames.size() << "\n";
            if (second) {
                for (std::size_t i = *second; i < std::min(frames.size(), *second + 12); ++i) {
                    std::cerr << "  " << i << " " << frames[i].start << " b" << frames[i].board
                              << " " << frames[i].type << "\n";
                }
            }
        }
        expect(cycle && *cycle > *second && frames[*cycle].board < 0
                && frames[*cycle].type == "output",
            "a cycle step goes to the host's next output frame");
        expect(vm->timeCursor() && *vm->timeCursor() >= frames[*cycle].start,
            "and the views show the machine there");
    }
    vm->setTimeCursor(std::nullopt);
    vm->setPaused(false);
    vm->stop();
    expect(!vm->running() && !vm->benchReady(), "stopped");

    // A group folded in the timeline stays folded for the next run.
    const auto unfolded = [&](const char* label) {
        const auto tracks = vm->timelineView().tracks;
        for (std::size_t i = 0; i + 1 < tracks.size(); ++i) {
            if (tracks[i].header && tracks[i].label.startsWith(QLatin1String(label))) {
                return !tracks[i + 1].header;
            }
        }
        return false;
    };
    vm->tabs()->setCurrentIndex(2);
    QWidget* canvas = vm->timelineCanvas();
    for (const auto& track : vm->timelineView().tracks) {
        if (track.header && track.label.startsWith(QLatin1String("Bus"))) {
            const QPointF at(100, track.y);
            QMouseEvent press(QEvent::MouseButtonPress, at, canvas->mapToGlobal(at),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, at, canvas->mapToGlobal(at),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &release);
        }
    }
    expect(!unfolded("Bus"), "the bus folded");

    // The coil test steps through the coils by itself.
    vm->benchTestBox()->setCurrentIndex(vm->benchTestBox()->findData(QStringLiteral("coils")));
    vm->start();
    expect(!unfolded("Bus"), "Start keeps the bus folded");
    expect(waitFor([&] { return vm->benchReady(); }, 30000), "the coil test's bench");
    mark = vm->state().journal().empty() ? 0 : vm->state().journal().back().seq;
    expect(waitFor([&] { return firedSince(mark, 19) > 0; }, 8000),
           "the coil test reaches the knocker");
    // Every frame on the wire, by sender: the host's output frames and the boards' answers.
    // A simulator from before io-boards 4c9a856 tells no frames.
    const bool frames = !vm->state().frames().empty();
    if (!frames) {
        std::cout << "skipped: bus frames (a simulator without frame events)\n";
    } else {
        const auto framesOf = [&](int board, const char* type) {
            int n = 0;
            for (const sim::Frame& f : vm->state().frames()) {
                n += f.board == board && f.type == type && f.crc ? 1 : 0;
            }
            return n;
        };
        expect(framesOf(-1, "output") > 50 && framesOf(-1, "config") > 0,
               "the host's output and config frames are on the wire");
        expect(framesOf(1, "switches") + framesOf(1, "noChange") > 50,
               "and board 1's answers to the switch token");
        // The whole run so far, summed up.
        vm->setTimeWindow(std::make_pair(vm->state().frames().front().start, vm->state().now()));
        const sim::BusSummary bus = vm->busSummary();
        const bool summed
            = bus.cycles > 50 && bus.chains > 50 && bus.wireLoad > 0 && bus.cycleMinMs > 0
            && bus.cycleMinMs <= bus.cycleAvgMs && bus.cycleAvgMs <= bus.cycleMaxMs;
        if (!summed) {
            std::cerr << "bus: " << bus.frames << " frames, " << bus.cycles << " cycles of "
                      << bus.cycleMinMs << " / " << bus.cycleAvgMs << " / " << bus.cycleMaxMs
                      << " ms, " << bus.chains << " chains\n";
        }
        expect(summed, "the bus: the host's cycles and the switch chain");
    }

    // Paused, the coil test fires nothing more; the run and its recording go on.
    vm->setPaused(true);
    // A pulse sent just before is let through.
    waitFor([&] { return false; }, 400);
    mark = vm->state().journal().empty() ? 0 : vm->state().journal().back().seq;
    const std::size_t framesBefore = vm->state().frames().size();
    waitFor([&] { return false; }, 2500);
    int pulses = 0;
    for (const sim::Event& e : vm->state().journal()) {
        pulses += e.seq > mark && e.kind == sim::Event::Kind::Output && e.on ? 1 : 0;
    }
    expect(pulses == 0, "paused, the coil test pulses no coil");
    expect(!frames || vm->state().frames().size() > framesBefore + 100,
           "while the bus keeps running");
    vm->setPaused(false);
    mark = vm->state().journal().empty() ? 0 : vm->state().journal().back().seq;
    expect(waitFor([&] {
        for (const sim::Event& e : vm->state().journal()) {
            if (e.seq > mark && e.kind == sim::Event::Kind::Output && e.on) {
                return true;
            }
        }
        return false;
    }, 3000),
           "going on, it pulses again");
    vm->stop();
    expect((!frames || !vm->state().frames().empty()) && !vm->state().journal().empty(),
           "stopped, the recording stays");
    vm->setTimeCursor(vm->state().now() / 2);
    expect(vm->timeCursor().has_value(), "and the views can go back in it");

    // The lamp test: Pause keeps the lamp lit that is lit, Go On steps to the next.
    vm->setTimeCursor(std::nullopt);
    vm->benchTestBox()->setCurrentIndex(vm->benchTestBox()->findData(QStringLiteral("lamps")));
    vm->start();
    expect(waitFor([&] { return vm->benchReady(); }, 30000), "the lamp test's bench");
    auto* pause = vm->findChild<QPushButton*>(QStringLiteral("pause"));
    expect(pause && pause->isVisible() && pause->text() == QLatin1String("Pause"),
           "the lamp test can pause");
    // The lamps' changes so far: LEDs and lamp outputs.
    const auto lampChanges = [&] {
        std::size_t n = 0;
        for (const auto& [key, channel] : vm->state().channels()) {
            n += key.kind == sim::ChannelKey::Kind::Led
                    || (key.kind == sim::ChannelKey::Kind::Output && channel.role == "lamp")
                ? channel.samples.size()
                : 0;
        }
        return n;
    };
    const std::size_t started = lampChanges();
    expect(waitFor([&] { return lampChanges() > started; }, 3000), "the lamp test steps");
    pause->click();
    expect(vm->paused() && pause->isChecked() && pause->text() == QLatin1String("Go On"),
           "Pause: the button says how to go on");
    expect(waitFor([&] {
        return vm->findChild<QLabel*>(QStringLiteral("status"))
            ->text()
            .contains(QLatin1String("lamp test paused at lamp"));
    }, 2000),
           "and the status line says the lamp test is paused, at which lamp");
    waitFor([&] { return false; }, 400);
    const std::size_t paused = lampChanges();
    waitFor([&] { return false; }, 2000);
    expect(lampChanges() == paused, "paused, the lamp test steps no further");
    bool lit = false;
    for (const model::Component* led : vm->game()->ofKind(model::ComponentKind::Led)) {
        lit = lit || vm->active(led->id);
    }
    for (const model::Component* o : vm->game()->ofKind(model::ComponentKind::Output)) {
        lit = lit || (model::textField(o->fields, "type") == "lamp" && vm->active(o->id));
    }
    expect(lit, "and the lamp it was at stays lit");
    pause->click();
    expect(!vm->paused() && pause->text() == QLatin1String("Pause"), "Go On: Pause again");
    // With one lamp number the next step is the same lamp, off and on in one output frame.
    std::set<int> numbers;
    for (const bus::BenchDevice& lamp : vm->bench().lamps) {
        numbers.insert(lamp.number);
    }
    expect(numbers.size() < 2 || waitFor([&] { return lampChanges() > paused; }, 2000),
           "it steps on");
    vm->stop();
    vm->close();
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication application(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("PPUC Config Tool Tests"));
    QApplication::setOrganizationDomain(QStringLiteral("tests.ppuc.org"));
    QApplication::setApplicationName(QStringLiteral("PPUC Config Tool Boards Tests"));
    QSettings().clear();
    if (ready()) {
        testScanWithoutProject();
        testFirmwareUpdate();
        testBenchAndCompare();
        testMainWindow();
        testVirtualMachineBench();
        testSimulatorSessionLeavesNothing();
    }
    if (g_failures > 0) {
        std::cerr << g_failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "Boards window tests passed\n";
    return 0;
}
