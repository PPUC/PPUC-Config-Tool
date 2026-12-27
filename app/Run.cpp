#include "Run.h"

#include "io/Utf8Path.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

#ifdef Q_OS_UNIX
#include <signal.h>
#include <unistd.h>
#endif

namespace ppucconfig::app {

namespace {

const QString kPpucKey = QStringLiteral("run/ppucPinmame");
const QString kVpxKey = QStringLiteral("run/vpx");
const QString kVpxPrefsKey = QStringLiteral("run/vpxPrefs");
const QString kStickFolderKey = QStringLiteral("run/stickGamesFolder");
const QString kLastStickKey = QStringLiteral("run/lastStick");
const QString kLuaLanguageServerKey = QStringLiteral("lua/languageServer");
const QString kFfmpegKey = QStringLiteral("media/ffmpeg");

QString firstExisting(const QStringList& candidates)
{
    for (const QString& candidate : candidates) {
        const QString executable = appExecutable(candidate);
        if (!executable.isEmpty() && QFileInfo(executable).isExecutable()) {
            return executable;
        }
    }
    return {};
}

} // namespace

RunSettings loadRunSettings()
{
    const QSettings settings;
    RunSettings run;
    run.ppucPinmame = settings.value(kPpucKey).toString();
    run.vpx = settings.value(kVpxKey).toString();
    run.vpxPrefs = settings.value(kVpxPrefsKey).toString();
    run.stickGamesFolder = settings.value(kStickFolderKey, QStringLiteral("ppuc")).toString();
    run.lastStick = settings.value(kLastStickKey).toString();
    run.luaLanguageServer = settings.value(kLuaLanguageServerKey).toString();
    run.ffmpeg = settings.value(kFfmpegKey).toString();
    return run;
}

void saveRunSettings(const RunSettings& run)
{
    QSettings settings;
    settings.setValue(kPpucKey, run.ppucPinmame);
    settings.setValue(kVpxKey, run.vpx);
    settings.setValue(kVpxPrefsKey, run.vpxPrefs);
    settings.setValue(kStickFolderKey, run.stickGamesFolder);
    settings.setValue(kLastStickKey, run.lastStick);
    settings.setValue(kLuaLanguageServerKey, run.luaLanguageServer);
    settings.setValue(kFfmpegKey, run.ffmpeg);
}

QString appExecutable(const QString& given)
{
    // A bundle chosen as a folder ends with a slash ("/Applications/VPinballX_BGFX.app/"), and
    // the setting keeps it as typed: the bundle is the same without it.
    QString path = given;
    while (path.size() > 1 &&
           (path.endsWith(QLatin1Char('/')) || path.endsWith(QLatin1Char('\\')))) {
        path.chop(1);
    }
    // A macOS bundle: Contents/MacOS/<its name>, or the one executable there.
    if (path.endsWith(QLatin1String(".app")) && QFileInfo(path).isDir()) {
        const QString macos = path + QStringLiteral("/Contents/MacOS/");
        const QString named = macos + QFileInfo(path).completeBaseName();
        if (QFileInfo(named).isExecutable()) {
            return named;
        }
        const QStringList entries = QDir(macos).entryList(QDir::Files | QDir::Executable);
        return entries.isEmpty() ? QString() : macos + entries.first();
    }
    return given;
}

bool isRunnable(const QString& path)
{
    if (path.isEmpty()) {
        return false;
    }
    const QFileInfo program(appExecutable(path));
    return program.isFile() && program.isExecutable();
}

std::filesystem::path kitFolderBesidePpuc(const RunSettings& settings)
{
    const QString ppuc = findPpucPinmame(settings);
    if (ppuc.isEmpty()) {
        return {};
    }
    const QByteArray folder = QFileInfo(ppuc).absolutePath().toUtf8();
    return io::pathFromUtf8(std::string(folder.constData(), static_cast<std::size_t>(folder.size()))) /
           "lua" / "kit";
}

QString findPpucPinmame(const RunSettings& settings)
{
    if (!settings.ppucPinmame.isEmpty()) {
        return appExecutable(settings.ppucPinmame);
    }
    // The ppuc a package brings, in ppuc/ beside the tool (packaging/package-windows.sh): the
    // version the tool was released with, before whatever else is on the PATH. Its board
    // simulator, bus tool and firmware are found beside it.
#ifdef Q_OS_WIN
    const QString bundled = QCoreApplication::applicationDirPath() +
                            QStringLiteral("/ppuc/ppuc-pinmame.exe");
#else
    const QString bundled = QCoreApplication::applicationDirPath() +
                            QStringLiteral("/ppuc/ppuc-pinmame");
#endif
    if (QFileInfo(bundled).isExecutable()) {
        return QFileInfo(bundled).absoluteFilePath();
    }
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("ppuc-pinmame"));
    if (!onPath.isEmpty()) {
        return onPath;
    }
    return firstExisting({QStringLiteral("/usr/local/bin/ppuc-pinmame"),
                          QStringLiteral("/usr/bin/ppuc-pinmame"),
                          QStringLiteral("/opt/ppuc/ppuc-pinmame")});
}

QString findScoreboardPreview(const RunSettings& settings)
{
    const QString chosen = QSettings().value(QString::fromLatin1(kScoreboardPreviewKey)).toString();
    if (!chosen.isEmpty()) {
        return chosen;
    }
    const QString name = QStringLiteral("ppuc-scoreboard-preview");
    if (const QString ppuc = findPpucPinmame(settings); !ppuc.isEmpty()) {
        const QString beside = QFileInfo(ppuc).dir().filePath(name);
        if (QFileInfo(beside).isExecutable()) {
            return beside;
        }
    }
    const QString onPath = QStandardPaths::findExecutable(name);
    if (!onPath.isEmpty()) {
        return onPath;
    }
    return firstExisting({QStringLiteral("/usr/local/bin/ppuc-scoreboard-preview"),
                          QStringLiteral("/usr/bin/ppuc-scoreboard-preview"),
                          QStringLiteral("/opt/ppuc/ppuc-scoreboard-preview")});
}

QString findBoardSimulator(const RunSettings& settings)
{
    const QString chosen = QSettings().value(QString::fromLatin1(kBoardSimulatorKey)).toString();
    if (!chosen.isEmpty()) {
        return chosen;
    }
    const QString name = QStringLiteral("ppuc-io-sim");
    // The file beside ppuc-pinmame has its .exe on Windows; findExecutable adds it itself.
#ifdef Q_OS_WIN
    const QString file = name + QStringLiteral(".exe");
#else
    const QString file = name;
#endif
    if (const QString ppuc = findPpucPinmame(settings); !ppuc.isEmpty()) {
        const QDir dir = QFileInfo(ppuc).dir();
        for (const QString& beside : {dir.filePath(file), dir.filePath(QStringLiteral("sim/") + file),
                                      dir.filePath(QStringLiteral("../sim/") + file)}) {
            if (QFileInfo(beside).isExecutable()) {
                return QFileInfo(beside).absoluteFilePath();
            }
        }
    }
    return QStandardPaths::findExecutable(name);
}

void runInOwnProcessGroup(QProcess& process)
{
#ifdef Q_OS_UNIX
    // In the child between fork and exec: setpgid is async-signal-safe.
    process.setChildProcessModifier([] { ::setpgid(0, 0); });
#else
    (void)process;
#endif
}

void endProcessGroup(qint64 pid)
{
#ifdef Q_OS_UNIX
    if (pid > 0) {
        ::kill(-static_cast<pid_t>(pid), SIGKILL);
    }
#else
    (void)pid;
#endif
}

QString findBusTool(const RunSettings& settings)
{
    const QString chosen = QSettings().value(QString::fromLatin1(kBusToolKey)).toString();
    if (!chosen.isEmpty()) {
        return chosen;
    }
    const QString name = QStringLiteral("ppuc-bus");
    if (const QString ppuc = findPpucPinmame(settings); !ppuc.isEmpty()) {
        const QString beside = QFileInfo(ppuc).dir().filePath(name);
        if (QFileInfo(beside).isExecutable()) {
            return QFileInfo(beside).absoluteFilePath();
        }
    }
    return QStandardPaths::findExecutable(name);
}

QString findFirmwareFolder(const RunSettings& settings)
{
    const QString chosen = QSettings().value(QString::fromLatin1(kFirmwareFolderKey)).toString();
    if (!chosen.isEmpty()) {
        return chosen;
    }
    if (const QString ppuc = findPpucPinmame(settings); !ppuc.isEmpty()) {
        const QString beside = QFileInfo(ppuc).dir().filePath(QStringLiteral("firmware"));
        if (QFileInfo(beside).isDir()) {
            return QFileInfo(beside).absoluteFilePath();
        }
    }
    return {};
}

QString findVideoPlay(const RunSettings& settings)
{
    const QString name = QStringLiteral("ppuc-video-play");
    if (const QString ppuc = findPpucPinmame(settings); !ppuc.isEmpty()) {
        const QString beside = QFileInfo(ppuc).dir().filePath(name);
        if (QFileInfo(beside).isExecutable()) {
            return beside;
        }
    }
    const QString preview = findScoreboardPreview(settings);
    if (!preview.isEmpty()) {
        const QString beside = QFileInfo(preview).dir().filePath(name);
        if (QFileInfo(beside).isExecutable()) {
            return beside;
        }
    }
    return QStandardPaths::findExecutable(name);
}

QString findFfmpeg(const RunSettings& settings)
{
    if (!settings.ffmpeg.isEmpty()) {
        return settings.ffmpeg;
    }
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!onPath.isEmpty()) {
        return onPath;
    }
    return firstExisting({QStringLiteral("/opt/homebrew/bin/ffmpeg"),
                          QStringLiteral("/usr/local/bin/ffmpeg")});
}

QString findVpx(const RunSettings& settings)
{
    if (!settings.vpx.isEmpty()) {
        return appExecutable(settings.vpx);
    }
    for (const char* name : {"VPinballX_GL", "VPinballX_BGFX", "VPinballX"}) {
        const QString onPath = QStandardPaths::findExecutable(QString::fromLatin1(name));
        if (!onPath.isEmpty()) {
            return onPath;
        }
    }
    return firstExisting({QStringLiteral("/Applications/VPinballX_GL.app"),
                          QStringLiteral("/Applications/VPinballX_BGFX.app"),
                          QStringLiteral("/Applications/VPinballX.app")});
}

QStringList serialPorts()
{
    QStringList ports;
    const QDir dev(QStringLiteral("/dev"));
    for (const QString& name :
         dev.entryList({QStringLiteral("cu.usbserial*"), QStringLiteral("cu.usbmodem*"),
                        QStringLiteral("cu.SLAB_USBtoUART*"), QStringLiteral("cu.wchusbserial*"),
                        QStringLiteral("ttyUSB*"), QStringLiteral("ttyACM*")},
                       QDir::System | QDir::Files | QDir::Readable | QDir::Writable, QDir::Name)) {
        ports << dev.filePath(name);
    }
#ifdef Q_OS_WIN
    for (int n = 1; n <= 20; ++n) {
        ports << QStringLiteral("COM%1").arg(n);
    }
#endif
    return ports;
}

QStringList ppucArguments(const QString& gameFolder, Connection connection,
                          const QString& serialPort, const QStringList& oneRun)
{
    QStringList arguments = {QStringLiteral("--game"), gameFolder};
    switch (connection) {
    case Connection::Boards:
        if (!serialPort.isEmpty()) {
            arguments << QStringLiteral("-s") << serialPort;
        }
        break;
    case Connection::Bench:
        arguments << QStringLiteral("--bench");
        break;
    case Connection::None:
        arguments << QStringLiteral("--no-serial");
        break;
    }
    return arguments << oneRun;
}

QStringList vpxArguments(const QString& table, const QString& prefs)
{
    QStringList arguments;
    if (!prefs.isEmpty()) {
        arguments << QStringLiteral("-PrefPath") << prefs;
    }
    return arguments << QStringLiteral("-Play") << table;
}

RunWindow::RunWindow(const QString& title, QWidget* parent)
    : QWidget(parent, Qt::Window)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("runWindow"));
    setWindowTitle(title);
    resize(820, 520);
    auto* layout = new QVBoxLayout(this);
    m_status = new QLabel(this);
    layout->addWidget(m_status);
    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_log->setMaximumBlockCount(20000);
    layout->addWidget(m_log, 1);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    m_stop = new QPushButton(tr("Stop"), this);
    buttons->addWidget(m_stop);
    layout->addLayout(buttons);
    connect(m_stop, &QPushButton::clicked, this, &RunWindow::stop);

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyReadStandardOutput, this,
            [this] { append(QString::fromLocal8Bit(m_process->readAllStandardOutput())); });
    connect(m_process, &QProcess::started, this, [this] {
        m_status->setText(tr("Running."));
        m_stop->setEnabled(true);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_status->setText(tr("Cannot start %1: %2")
                                  .arg(m_process->program(), m_process->errorString()));
            m_stop->setEnabled(false);
        }
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_status->setText(status == QProcess::CrashExit ? tr("Ended: it crashed or was stopped.")
                                                        : tr("Ended with exit code %1.").arg(code));
        m_stop->setEnabled(false);
    });
}

RunWindow::~RunWindow()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(3000);
    }
}

void RunWindow::start(const QString& program, const QStringList& arguments,
                      const QString& workingDirectory)
{
    append(QStringLiteral("$ %1 %2\n").arg(program, arguments.join(QLatin1Char(' '))));
    m_status->setText(tr("Starting..."));
    if (!workingDirectory.isEmpty()) {
        m_process->setWorkingDirectory(workingDirectory);
    } else {
        m_process->setWorkingDirectory(QFileInfo(program).absolutePath());
    }
    m_process->start(program, arguments);
}

bool RunWindow::isRunning() const
{
    return m_process->state() != QProcess::NotRunning;
}

QString RunWindow::log() const
{
    return m_log->toPlainText();
}

void RunWindow::append(const QString& text)
{
    m_log->moveCursor(QTextCursor::End);
    m_log->insertPlainText(text);
    m_log->moveCursor(QTextCursor::End);
}

void RunWindow::stop()
{
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }
    // Asked to end first, as Ctrl+C would, so that it leaves the boards and its state in order.
    m_process->terminate();
    if (!m_process->waitForFinished(4000)) {
        m_process->kill();
    }
}

void RunWindow::closeEvent(QCloseEvent* event)
{
    stop();
    event->accept();
}

} // namespace ppucconfig::app
