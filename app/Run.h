#pragma once

#include <filesystem>

#include <QProcess>
#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace ppucconfig::app {

// Running a variant from the tool: with ppuc-pinmame, on the boards through a USB-RS485 adapter
// or on the desk, or a custom game in Visual Pinball X. Where the programs are is a setting
// (Settings -> Run), found on the PATH and in the usual places when it is not set.

struct RunSettings {
    // ppuc-pinmame's executable.
    QString ppucPinmame;
    // Visual Pinball X: its executable or, on macOS, its .app.
    QString vpx;
    // VPX's settings folder (-PrefPath): its VPinballX.ini, and plugins/ with the PPUC plugin.
    // Empty: VPX's own.
    QString vpxPrefs;
    // The folder of the USB stick ppuc-menu lists, relative to the stick ("ppuc": the stick
    // is /userdata on zedmdos, and ppuc-menu runs with --games-dir /userdata/ppuc).
    QString stickGamesFolder;
    // The stick last exported to.
    QString lastStick;
    // lua-language-server, for the rules editor (LuaLanguageServer.h); empty: found by itself.
    QString luaLanguageServer;
    // ffmpeg with libx265, for converting PUP packs (PupConvertDialog.h); empty: found by itself.
    QString ffmpeg;
};

[[nodiscard]] RunSettings loadRunSettings();
void saveRunSettings(const RunSettings& settings);

// The program to start: the setting, else one found on the PATH or where it is usually
// installed; empty when there is none. A macOS .app is its executable inside.
// A program that can be started: an executable file, or a macOS .app with one.
[[nodiscard]] bool isRunnable(const QString& path);
[[nodiscard]] QString findPpucPinmame(const RunSettings& settings);
// PPUC's game kit beside that ppuc-pinmame (its lua/kit); empty without a ppuc-pinmame. The folder
// need not be there.
[[nodiscard]] std::filesystem::path kitFolderBesidePpuc(const RunSettings& settings);
[[nodiscard]] QString findVpx(const RunSettings& settings);
// ppuc's ppuc-scoreboard-preview, which draws a scoreboard into a PNG: the one chosen (QSettings
// run/scoreboardPreview), else the one beside ppuc-pinmame, else one on the PATH.
[[nodiscard]] QString findScoreboardPreview(const RunSettings& settings);
// ppuc-video-play, ppuc's player of a game's video modes on the desktop: beside
// ppuc-pinmame, or on the PATH. Empty when there is none.
[[nodiscard]] QString findVideoPlay(const RunSettings& settings);
// ffmpeg: the one chosen, else one on the PATH, else Homebrew's (an app started from the Finder
// has no Homebrew in its PATH). Empty when there is none.
[[nodiscard]] QString findFfmpeg(const RunSettings& settings);
inline constexpr const char* kScoreboardPreviewKey = "run/scoreboardPreview";
// io-boards' board simulator, ppuc-io-sim, for the Virtual Machine: the one chosen (QSettings
// run/boardSimulator), else beside ppuc-pinmame or in its sim/ folder (ppuc's build.sh puts it
// there), else one on the PATH. Empty when there is none.
[[nodiscard]] QString findBoardSimulator(const RunSettings& settings);
inline constexpr const char* kBoardSimulatorKey = "run/boardSimulator";
// ppuc's ppuc-bus, the Boards window's way to the boards: the one chosen (QSettings run/busTool),
// else beside ppuc-pinmame, else one on the PATH. Empty when there is none.
[[nodiscard]] QString findBusTool(const RunSettings& settings);

// A program the tool starts and must not outlive it: in a process group of its own, so that
// endProcessGroup() takes along what it started in turn (the board simulator's board
// processes). Nothing on Windows, which has no process groups.
void runInOwnProcessGroup(QProcess& process);
// Kills what is left of the group a process led; the process's id, from before it ended.
void endProcessGroup(qint64 pid);
inline constexpr const char* kBusToolKey = "run/busTool";
// The firmware images ppuc comes with (its firmware/ folder beside ppuc-pinmame), or the folder
// chosen in the Boards window (QSettings run/firmwareFolder). Empty when there is none.
[[nodiscard]] QString findFirmwareFolder(const RunSettings& settings);
inline constexpr const char* kFirmwareFolderKey = "run/firmwareFolder";
[[nodiscard]] QString appExecutable(const QString& path);

// The serial ports a USB-RS485 adapter shows up as: /dev/cu.usbserial*, /dev/ttyUSB*, ...
[[nodiscard]] QStringList serialPorts();

// How ppuc-pinmame talks to the boards.
enum class Connection {
    // On the boards, through the serial port.
    Boards,
    // No boards: a ball model answers the coils (--bench).
    Bench,
    // No boards and nothing answering (--no-serial).
    None,
};

// ppuc-pinmame's arguments for the game folder; `oneRun` are the diagnostics chosen for this run
// (--debug-switches, --coil-test, ...), which a project does not keep (model/IniTiers.h).
[[nodiscard]] QStringList ppucArguments(const QString& gameFolder, Connection connection,
                                        const QString& serialPort,
                                        const QStringList& oneRun = {});
// Visual Pinball X's, to play the table, with the settings folder when there is one.
[[nodiscard]] QStringList vpxArguments(const QString& table, const QString& prefs = {});

// A window that runs a program and shows what it writes, until it ends or Stop ends it.
// Closing the window stops the program.
class RunWindow : public QWidget {
    Q_OBJECT

public:
    RunWindow(const QString& title, QWidget* parent = nullptr);
    ~RunWindow() override;

    void start(const QString& program, const QStringList& arguments,
               const QString& workingDirectory = {});
    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] QString log() const;
    [[nodiscard]] QProcess* process() const { return m_process; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void append(const QString& text);
    void stop();

    QProcess* m_process = nullptr;
    QPlainTextEdit* m_log = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_stop = nullptr;
};

} // namespace ppucconfig::app
