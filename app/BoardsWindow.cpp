#include "BoardsWindow.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#include "BusSession.h"
#include "ComponentEditor.h"
#include "Run.h"
#include "SimulatorSession.h"
#include "Translations.h"

namespace ppucconfig::app {

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

QTableWidgetItem* cell(const QString& text, const QVariant& data = {})
{
    auto* item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    if (data.isValid()) {
        item->setData(Qt::UserRole, data);
    }
    return item;
}

QTableWidget* table(const QString& name, const QStringList& headers)
{
    auto* t = new QTableWidget(0, static_cast<int>(headers.size()));
    t->setObjectName(name);
    t->setHorizontalHeaderLabels(headers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->verticalHeader()->setVisible(false);
    t->horizontalHeader()->setStretchLastSection(true);
    return t;
}

// The selected rows' first column's data.
std::vector<int> selectedNumbers(const QTableWidget* t)
{
    std::vector<int> numbers;
    for (const QModelIndex& index : t->selectionModel()->selectedRows()) {
        if (const QTableWidgetItem* item = t->item(index.row(), 0)) {
            numbers.push_back(item->data(Qt::UserRole).toInt());
        }
    }
    std::sort(numbers.begin(), numbers.end());
    return numbers;
}

// What a plan's decision means, for people.
QString decisionText(const std::string& decision)
{
    if (decision == "update") {
        return BoardsWindow::tr("will be updated");
    }
    if (decision == "noAnswer") {
        return BoardsWindow::tr("did not report its version: flash it over USB");
    }
    if (decision == "noImage") {
        return BoardsWindow::tr("no image for its type");
    }
    if (decision == "otherType") {
        return BoardsWindow::tr("the image is for another board type");
    }
    if (decision == "upToDate") {
        return BoardsWindow::tr("up to date");
    }
    if (decision == "otherBuild") {
        return BoardsWindow::tr("another build of the same version: allow it below");
    }
    if (decision == "boardNewer") {
        return BoardsWindow::tr("runs newer firmware: allow older firmware below");
    }
    if (decision == "notValidated") {
        return BoardsWindow::tr("this board type never ran on real hardware: allow it below");
    }
    return fromUtf8(decision);
}

QString stateText(bus::BoardState state)
{
    switch (state) {
    case bus::BoardState::Present:
        return BoardsWindow::tr("present");
    case bus::BoardState::Missing:
        return BoardsWindow::tr("missing");
    case bus::BoardState::Virtual:
        return BoardsWindow::tr("virtual (played by the host)");
    case bus::BoardState::VirtualAnswers:
        return BoardsWindow::tr("virtual, but a board answers");
    case bus::BoardState::NotConfigured:
        return BoardsWindow::tr("not in the project");
    case bus::BoardState::TypeDiffers:
        return BoardsWindow::tr("another type");
    }
    return {};
}

// The boards a simulator runs when no project is open.
constexpr const char* kSimulatorBoards = "ppucVersion: 1\nboards:\n"
                                         "  -\n    number: 1\n    type: IO_16_8_1\n"
                                         "  -\n    number: 2\n    type: Opto_16\n";

} // namespace

BoardsWindow::BoardsWindow(std::function<const model::Game*()> game,
                           ExportGameFolder exportGameFolder, QWidget* parent)
    : QWidget(parent, Qt::Window)
    , m_game(std::move(game))
    , m_export(std::move(exportGameFolder))
{
    setObjectName(QStringLiteral("boards"));
    setWindowTitle(tr("Boards"));
    m_session = new BusSession(this);
    m_simulator = new SimulatorSession(this);
    m_simulatorWait = new QTimer(this);
    m_simulatorWait->setInterval(100);

    auto* layout = new QVBoxLayout(this);
    auto* bar = new QHBoxLayout;
    m_port = new QComboBox;
    m_port->setObjectName(QStringLiteral("port"));
    m_port->setAccessibleName(tr("Serial port"));
    m_port->setEditable(true);
    m_port->setMinimumContentsLength(24);
    auto* refreshPorts = new QPushButton(tr("Refresh"));
    refreshPorts->setToolTip(tr("Look for USB-RS485 adapters again"));
    m_connect = new QPushButton(tr("Connect"));
    m_connect->setObjectName(QStringLiteral("connect"));
    m_status = new QLabel(tr("Not connected"));
    m_status->setObjectName(QStringLiteral("status"));
    bar->addWidget(new QLabel(tr("Port:")));
    bar->addWidget(m_port, 1);
    bar->addWidget(refreshPorts);
    bar->addWidget(m_connect);
    bar->addWidget(m_status, 2);
    layout->addLayout(bar);

    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("tabs"));
    m_tabs->addTab(makeBoardsTab(), tr("Boards"));
    m_tabs->addTab(makeFirmwareTab(), tr("Firmware"));
    m_tabs->addTab(makeBenchTab(), tr("Bench"));
    m_tabs->addTab(makeCompareTab(), tr("Compare"));
    m_log = new QPlainTextEdit;
    m_log->setObjectName(QStringLiteral("log"));
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(5000);
    m_log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto* split = new QSplitter(Qt::Vertical);
    split->addWidget(m_tabs);
    split->addWidget(m_log);
    split->setStretchFactor(0, 4);
    split->setStretchFactor(1, 1);
    layout->addWidget(split, 1);

    fillPorts();
    connect(refreshPorts, &QPushButton::clicked, this, &BoardsWindow::fillPorts);
    connect(m_connect, &QPushButton::clicked, this, [this] {
        if (isConnected() || m_session->running() || m_simulator->running()) {
            disconnectBus();
        } else {
            connectBus();
        }
    });
    connect(m_session, &BusSession::ready, this, [this] {
        say(tr("Connected to %1.").arg(m_session->port()));
        updateControls();
        scan();
    });
    connect(m_session, &BusSession::busEvent, this, &BoardsWindow::onEvent);
    connect(m_session, &BusSession::commandDone, this, &BoardsWindow::onCommandDone);
    connect(m_session, &BusSession::log, this, &BoardsWindow::say);
    connect(m_session, &BusSession::finished, this, &BoardsWindow::onFinished);
    connect(m_simulator, &SimulatorSession::output, this, &BoardsWindow::say);
    connect(m_simulator, &SimulatorSession::finished, this, [this](const QString& why) {
        if (!why.isEmpty()) {
            fail(why);
        }
        disconnectBus();
    });
    connect(m_simulatorWait, &QTimer::timeout, this, [this] {
        if (m_simulator->listening()) {
            m_simulatorWait->stop();
            startBusTool(m_simulator->busPort());
        }
    });
    resize(980, 680);
    updateControls();
}

BoardsWindow::~BoardsWindow()
{
    m_session->disconnect(this);
    m_simulator->disconnect(this);
    m_session->stop();
    m_simulator->stop();
}

QWidget* BoardsWindow::makeBoardsTab()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* buttons = new QHBoxLayout;
    m_scan = new QPushButton(tr("Scan"));
    m_scan->setObjectName(QStringLiteral("scan"));
    m_scan->setToolTip(tr("Ask every address 0 to 7 which board it is"));
    m_diagnose = new QPushButton(tr("Diagnostics"));
    m_diagnose->setObjectName(QStringLiteral("diagnose"));
    m_diagnose->setToolTip(tr("The selected board's own counters (firmware 0.5.7 or later)"));
    buttons->addWidget(m_scan);
    buttons->addWidget(m_diagnose);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_boardTable = table(QStringLiteral("boardTable"),
                         {tr("Address"), tr("Type"), tr("Firmware"), tr("Build"), tr("Last start"),
                          tr("High power"), tr("Coin door"), tr("Frames"), tr("CRC errors")});
    m_boardTable->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(m_boardTable, 2);
    m_details = new QPlainTextEdit;
    m_details->setObjectName(QStringLiteral("details"));
    m_details->setReadOnly(true);
    layout->addWidget(m_details, 1);
    connect(m_scan, &QPushButton::clicked, this, &BoardsWindow::scan);
    connect(m_diagnose, &QPushButton::clicked, this, [this] {
        const std::vector<int> boards = selectedNumbers(m_boardTable);
        if (!boards.empty()) {
            queryDiagnostics(boards.front());
        }
    });
    return page;
}

QWidget* BoardsWindow::makeFirmwareTab()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* source = new QGroupBox(tr("Images"));
    auto* form = new QGridLayout(source);
    m_fromFolder = new QRadioButton(tr("The newest image of each type in a folder"));
    m_fromFolder->setObjectName(QStringLiteral("fromFolder"));
    m_fromFile = new QRadioButton(tr("One file"));
    m_fromFile->setObjectName(QStringLiteral("fromFile"));
    m_fromFolder->setChecked(true);
    m_folder = new QLineEdit(findFirmwareFolder(loadRunSettings()));
    m_folder->setObjectName(QStringLiteral("firmwareFolder"));
    m_folder->setPlaceholderText(tr("ppuc's firmware folder"));
    m_file = new QLineEdit;
    m_file->setObjectName(QStringLiteral("firmwareFile"));
    m_file->setPlaceholderText(tr("<board type>-<version>.uf2"));
    auto* browseFolder = new QPushButton(tr("Choose..."));
    auto* browseFile = new QPushButton(tr("Choose..."));
    form->addWidget(m_fromFolder, 0, 0);
    form->addWidget(m_folder, 0, 1);
    form->addWidget(browseFolder, 0, 2);
    form->addWidget(m_fromFile, 1, 0);
    form->addWidget(m_file, 1, 1);
    form->addWidget(browseFile, 1, 2);
    layout->addWidget(source);

    // Off every time the window opens: these are decisions for this update, not settings.
    m_allowDowngrade = new QCheckBox(tr("Allow older firmware"));
    m_allowDowngrade->setObjectName(QStringLiteral("allowDowngrade"));
    m_allowDev = new QCheckBox(tr("Allow another build of the same version"));
    m_allowDev->setObjectName(QStringLiteral("allowDev"));
    m_allowUnvalidated = new QCheckBox(tr("Allow board types never run on real hardware"));
    m_allowUnvalidated->setObjectName(QStringLiteral("allowUnvalidated"));
    m_allowUnvalidated->setToolTip(
        tr("Their pin maps are unchecked: a wrong one drives an output into an input."));
    auto* allow = new QHBoxLayout;
    allow->addWidget(m_allowDowngrade);
    allow->addWidget(m_allowDev);
    allow->addWidget(m_allowUnvalidated);
    allow->addStretch(1);
    layout->addLayout(allow);

    auto* buttons = new QHBoxLayout;
    m_check = new QPushButton(tr("Check"));
    m_check->setObjectName(QStringLiteral("check"));
    m_check->setToolTip(tr("What an update would do to each board"));
    m_updateSelected = new QPushButton(tr("Update Selected"));
    m_updateSelected->setObjectName(QStringLiteral("updateSelected"));
    m_updateAll = new QPushButton(tr("Update All"));
    m_updateAll->setObjectName(QStringLiteral("updateAll"));
    buttons->addWidget(m_check);
    buttons->addWidget(m_updateSelected);
    buttons->addWidget(m_updateAll);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_powerWarning = new QLabel(
        tr("<b>Do not switch the machine off.</b> A board interrupted while it writes its "
           "flash needs a USB cable to recover."));
    m_powerWarning->setObjectName(QStringLiteral("powerWarning"));
    m_powerWarning->setVisible(false);
    layout->addWidget(m_powerWarning);
    m_planTable = table(QStringLiteral("planTable"), {tr("Board"), tr("Running"), tr("Image"),
                                                      tr("What happens"), tr("Progress")});
    layout->addWidget(m_planTable, 1);

    connect(browseFolder, &QPushButton::clicked, this, [this] {
        const QString folder =
            QFileDialog::getExistingDirectory(this, tr("Firmware Folder"), m_folder->text());
        if (!folder.isEmpty()) {
            setFirmwareFolder(folder);
        }
    });
    connect(browseFile, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Firmware Image"), m_file->text(), tr("UF2 images (*.uf2)"));
        if (!file.isEmpty()) {
            setFirmwareImage(file);
        }
    });
    for (QCheckBox* box : {m_allowDowngrade, m_allowDev, m_allowUnvalidated}) {
        connect(box, &QCheckBox::toggled, this, [this] {
            if (isConnected()) {
                planUpdate();
            }
        });
    }
    connect(m_check, &QPushButton::clicked, this, &BoardsWindow::planUpdate);
    connect(m_updateSelected, &QPushButton::clicked, this,
            [this] { updateBoards(selectedNumbers(m_planTable)); });
    connect(m_updateAll, &QPushButton::clicked, this, &BoardsWindow::updateAll);
    return page;
}

QWidget* BoardsWindow::makeBenchTab()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* buttons = new QHBoxLayout;
    m_benchButton = new QPushButton(tr("Start Bench"));
    m_benchButton->setObjectName(QStringLiteral("benchButton"));
    m_benchButton->setToolTip(tr("Configure the boards with the project and drive them by hand"));
    m_allOff = new QPushButton(tr("All Off"));
    m_allOff->setObjectName(QStringLiteral("allOff"));
    buttons->addWidget(m_benchButton);
    buttons->addWidget(m_allOff);
    buttons->addWidget(new QLabel(tr("A coil is only pulsed: for its maximum pulse time, at most "
                                     "100 ms, one coil at a time.")),
                       1);
    layout->addLayout(buttons);

    m_switchTable = table(QStringLiteral("switchTable"), {tr("Switch"), tr("Name"), tr("State")});
    m_coilTable = table(QStringLiteral("coilTable"), {tr("Coil"), tr("Name"), tr("Pulse")});
    m_lampTable = table(QStringLiteral("lampTable"), {tr("Lamp"), tr("Name"), tr("On")});
    auto* coilButtons = new QHBoxLayout;
    auto* pulse = new QPushButton(tr("Pulse"));
    pulse->setObjectName(QStringLiteral("pulse"));
    coilButtons->addWidget(pulse);
    coilButtons->addStretch(1);
    auto* lampButtons = new QHBoxLayout;
    auto* colour = new QPushButton(tr("Colour..."));
    auto* configured = new QPushButton(tr("Configured Colour"));
    lampButtons->addWidget(colour);
    lampButtons->addWidget(configured);
    lampButtons->addStretch(1);
    auto* gi = new QHBoxLayout;
    m_giString = new QSpinBox;
    m_giString->setRange(1, 5);
    m_giString->setAccessibleName(tr("GI string"));
    m_giLevel = new QSpinBox;
    m_giLevel->setRange(0, 8);
    m_giLevel->setAccessibleName(tr("GI level"));
    auto* setGiButton = new QPushButton(tr("Set GI"));
    gi->addWidget(new QLabel(tr("GI string:")));
    gi->addWidget(m_giString);
    gi->addWidget(new QLabel(tr("Level:")));
    gi->addWidget(m_giLevel);
    gi->addWidget(setGiButton);
    gi->addStretch(1);

    auto* columns = new QHBoxLayout;
    auto* switches = new QVBoxLayout;
    switches->addWidget(m_switchTable);
    auto* coils = new QVBoxLayout;
    coils->addWidget(m_coilTable);
    coils->addLayout(coilButtons);
    auto* lamps = new QVBoxLayout;
    lamps->addWidget(m_lampTable);
    lamps->addLayout(lampButtons);
    lamps->addLayout(gi);
    columns->addLayout(switches);
    columns->addLayout(coils);
    columns->addLayout(lamps);
    layout->addLayout(columns, 1);

    connect(m_benchButton, &QPushButton::clicked, this, [this] {
        if (m_benchRunning) {
            stopBench();
        } else {
            startBench();
        }
    });
    connect(m_allOff, &QPushButton::clicked, this, &BoardsWindow::allOff);
    connect(pulse, &QPushButton::clicked, this, [this] {
        for (const int coil : selectedNumbers(m_coilTable)) {
            pulseCoil(coil);
        }
    });
    connect(m_coilTable, &QTableWidget::cellDoubleClicked, this, [this](int row) {
        if (const QTableWidgetItem* item = m_coilTable->item(row, 0)) {
            pulseCoil(item->data(Qt::UserRole).toInt());
        }
    });
    connect(m_lampTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item->column() == 2 && m_benchRunning) {
            if (const QTableWidgetItem* number = m_lampTable->item(item->row(), 0)) {
                setLamp(number->data(Qt::UserRole).toInt(), item->checkState() == Qt::Checked);
            }
        }
    });
    connect(colour, &QPushButton::clicked, this, [this] {
        const std::vector<int> lamps = selectedNumbers(m_lampTable);
        if (lamps.empty()) {
            return;
        }
        const QColor c = QColorDialog::getColor(Qt::white, this, tr("Lamp Colour"));
        if (c.isValid()) {
            for (const int lamp : lamps) {
                setLampColor(lamp, static_cast<uint32_t>(c.rgb() & 0xffffff));
            }
        }
    });
    connect(configured, &QPushButton::clicked, this, [this] {
        for (const int lamp : selectedNumbers(m_lampTable)) {
            setLampColor(lamp, std::nullopt);
        }
    });
    connect(setGiButton, &QPushButton::clicked, this,
            [this] { setGi(m_giString->value(), m_giLevel->value()); });
    return page;
}

QWidget* BoardsWindow::makeCompareTab()
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->addWidget(new QLabel(
        tr("The boards found on the bus against the project's. What is wrong is also in the "
           "Issues list while the window is connected. Double-click a board to open it.")));
    m_compareTable = table(QStringLiteral("compareTable"),
                           {tr("Address"), tr("Project"), tr("Configured"), tr("Found"),
                            tr("Firmware"), tr("State")});
    layout->addWidget(m_compareTable, 1);
    connect(m_compareTable, &QTableWidget::cellDoubleClicked, this, [this](int row) {
        if (const QTableWidgetItem* item = m_compareTable->item(row, 1)) {
            const std::string id = item->data(Qt::UserRole).toString().toStdString();
            if (!id.empty()) {
                Q_EMIT openRequested(id);
            }
        }
    });
    return page;
}

void BoardsWindow::fillPorts()
{
    const QString current = m_port->currentData().toString().isEmpty()
                                ? m_port->currentText()
                                : m_port->currentData().toString();
    m_port->clear();
    for (const QString& port : serialPorts()) {
        m_port->addItem(port, port);
    }
    m_port->addItem(tr("Board simulator"), QString::fromLatin1(kSimulatorPort));
    if (!current.isEmpty()) {
        setPort(current);
    }
}

void BoardsWindow::setPort(const QString& port)
{
    const int index = m_port->findData(port);
    if (index >= 0) {
        m_port->setCurrentIndex(index);
    } else {
        m_port->setEditText(port);
    }
}

QString BoardsWindow::port() const
{
    const int index = m_port->findText(m_port->currentText());
    if (index >= 0 && !m_port->itemData(index).toString().isEmpty()) {
        return m_port->itemData(index).toString();
    }
    return m_port->currentText().trimmed();
}

bool BoardsWindow::isConnected() const
{
    return m_session->isReady();
}

bool BoardsWindow::isBusy() const
{
    return m_session->busy() || m_updating >= 0 || m_simulatorWait->isActive() ||
           (m_session->running() && !m_session->isReady());
}

void BoardsWindow::connectBus()
{
    disconnectBus();
    m_lastError.clear();
    const QString chosen = port();
    if (chosen != QLatin1String(kSimulatorPort)) {
        startBusTool(chosen);
        return;
    }
    // The simulator runs the project's boards, or two boards when no project is open.
    QString error;
    QString folder;
    if (m_game()) {
        const std::optional<QString> exported = m_export(&error);
        if (!exported) {
            fail(error);
            return;
        }
        folder = *exported;
        m_gameFolder = folder;
    } else {
        m_simulatorFolder = std::make_unique<QTemporaryDir>();
        QFile yaml(m_simulatorFolder->filePath(QStringLiteral("io-boards.yaml")));
        if (!yaml.open(QIODevice::WriteOnly) || yaml.write(kSimulatorBoards) < 0) {
            fail(tr("No folder for the simulator's boards."));
            return;
        }
        yaml.close();
        folder = m_simulatorFolder->path();
    }
    const QString simulator = findBoardSimulator(loadRunSettings());
    if (!m_simulator->start(simulator, folder, QString(), {}, &error)) {
        fail(error);
        return;
    }
    say(tr("The board simulator runs the boards of %1.").arg(QDir::toNativeSeparators(folder)));
    m_simulatorWait->start();
    updateControls();
}

void BoardsWindow::startBusTool(const QString& port)
{
    QString error;
    if (!m_session->start(findBusTool(loadRunSettings()), port, &error)) {
        fail(error);
        m_simulator->stop();
        updateControls();
        return;
    }
    m_status->setText(tr("Opening %1...").arg(port));
    updateControls();
}

void BoardsWindow::disconnectBus()
{
    m_simulatorWait->stop();
    const bool was = m_session->running() || m_simulator->running();
    m_session->stop();
    m_simulator->stop();
    m_benchRunning = false;
    m_updateQueue.clear();
    m_updating = -1;
    m_coilsOn.clear();
    if (was) {
        say(tr("Disconnected."));
    }
    // Findings of a bus that is gone are no findings.
    const bool hadIssues = !m_comparison.issues.empty();
    m_boards.clear();
    m_comparison = {};
    showBoards();
    showBench();
    showCompare();
    updateControls();
    if (hadIssues) {
        Q_EMIT issuesChanged();
    }
}

void BoardsWindow::scan()
{
    if (!isConnected() || m_benchRunning) {
        return;
    }
    m_scanId = m_session->send("scan");
    m_boards.clear();
    m_stats.clear();
    updateControls();
}

void BoardsWindow::queryDiagnostics(int board)
{
    if (isConnected() && !m_benchRunning) {
        m_session->send("diagnostics", {bus::arg("board", board)});
    }
}

void BoardsWindow::setFirmwareFolder(const QString& folder)
{
    m_folder->setText(folder);
    m_fromFolder->setChecked(true);
    QSettings().setValue(QString::fromLatin1(kFirmwareFolderKey), folder);
}

void BoardsWindow::setFirmwareImage(const QString& file)
{
    m_file->setText(file);
    m_fromFile->setChecked(true);
}

std::vector<bus::Argument> BoardsWindow::firmwareArguments() const
{
    std::vector<bus::Argument> args;
    if (m_fromFile->isChecked()) {
        args.push_back(bus::arg("image", m_file->text().toStdString()));
    } else {
        args.push_back(bus::arg("firmwarePath", m_folder->text().toStdString()));
    }
    args.push_back(bus::flagArg("allowDowngrade", m_allowDowngrade->isChecked()));
    args.push_back(bus::flagArg("allowDev", m_allowDev->isChecked()));
    args.push_back(bus::flagArg("allowUnvalidated", m_allowUnvalidated->isChecked()));
    return args;
}

void BoardsWindow::planUpdate()
{
    if (!isConnected() || m_benchRunning || m_updating >= 0) {
        return;
    }
    if (m_fromFile->isChecked()) {
        const QString name = QFileInfo(m_file->text()).fileName();
        if (!bus::parseFirmwareName(name.toStdString())) {
            fail(tr("%1 does not say which board type and version it is. Firmware images are "
                    "named <board type>-<version>.uf2, as ppuc's are.")
                     .arg(name.isEmpty() ? tr("No file") : name));
            return;
        }
    } else if (m_folder->text().isEmpty()) {
        fail(tr("Choose the folder with the firmware images."));
        return;
    }
    m_plan.clear();
    m_progress.clear();
    m_session->send("plan", firmwareArguments());
    updateControls();
}

void BoardsWindow::updateBoards(const std::vector<int>& boards)
{
    if (!isConnected() || m_benchRunning || m_updating >= 0) {
        return;
    }
    m_updateQueue.clear();
    for (const int board : boards) {
        const auto p = m_plan.find(board);
        if (p != m_plan.end() && p->second.decision == "update") {
            m_updateQueue.push_back(board);
        }
    }
    if (m_updateQueue.empty()) {
        fail(tr("No board to update: check the plan first."));
        return;
    }
    m_powerWarning->setVisible(true);
    updateNext();
}

void BoardsWindow::updateAll()
{
    std::vector<int> boards;
    for (const auto& [board, entry] : m_plan) {
        boards.push_back(board);
    }
    updateBoards(boards);
}

void BoardsWindow::updateNext()
{
    if (m_updateQueue.empty()) {
        m_updating = -1;
        m_powerWarning->setVisible(false);
        say(tr("Firmware update finished."));
        updateControls();
        // What the boards run now.
        planUpdate();
        return;
    }
    m_updating = m_updateQueue.front();
    m_updateQueue.erase(m_updateQueue.begin());
    m_updateResults[m_updating].clear();
    m_backVersion.erase(m_updating);
    std::vector<bus::Argument> args = firmwareArguments();
    args.insert(args.begin(), bus::arg("board", m_updating));
    say(tr("Updating board %1...").arg(m_updating));
    m_updateId = m_session->send("update", args);
    updateControls();
}

void BoardsWindow::startBench()
{
    if (!isConnected() || m_benchRunning || m_updating >= 0) {
        return;
    }
    if (!m_game()) {
        fail(tr("The bench needs a project: it configures the boards with it."));
        return;
    }
    if (m_gameFolder.isEmpty() || !QFileInfo::exists(m_gameFolder)) {
        QString error;
        const std::optional<QString> exported = m_export(&error);
        if (!exported) {
            fail(error);
            return;
        }
        m_gameFolder = *exported;
    }
    m_switchStates.clear();
    m_coilsOn.clear();
    m_benchId = m_session->send("bench", {bus::arg("gameFolder", m_gameFolder.toStdString())});
    say(tr("Configuring the boards with the project..."));
    updateControls();
}

void BoardsWindow::stopBench()
{
    if (m_benchRunning) {
        m_closeId = m_session->send("close");
    }
}

void BoardsWindow::pulseCoil(int number, int pulseMs)
{
    if (!m_benchRunning) {
        return;
    }
    std::vector<bus::Argument> args = {bus::arg("number", number)};
    if (pulseMs > 0) {
        args.push_back(bus::arg("pulseMs", pulseMs));
    }
    m_session->send("coil", args);
}

void BoardsWindow::setLamp(int number, bool on)
{
    if (m_benchRunning) {
        m_session->send("lamp", {bus::arg("number", number), bus::flagArg("on", on)});
    }
}

void BoardsWindow::setLampColor(int number, std::optional<uint32_t> rgb)
{
    if (!m_benchRunning) {
        return;
    }
    std::vector<bus::Argument> args = {bus::arg("number", number)};
    if (rgb) {
        args.push_back(bus::arg("rgb", QStringLiteral("%1").arg(*rgb, 6, 16, QLatin1Char('0'))
                                           .toStdString()));
    }
    m_session->send("lampColor", args);
}

void BoardsWindow::setGi(int string, int level)
{
    if (m_benchRunning) {
        m_session->send("gi", {bus::arg("string", string), bus::arg("level", level)});
    }
}

void BoardsWindow::allOff()
{
    if (m_benchRunning) {
        m_session->send("allOff");
        for (int row = 0; row < m_lampTable->rowCount(); ++row) {
            if (QTableWidgetItem* on = m_lampTable->item(row, 2)) {
                const QSignalBlocker block(m_lampTable);
                on->setCheckState(Qt::Unchecked);
            }
        }
    }
}

void BoardsWindow::onEvent(const bus::Event& event)
{
    if (event.ev == "board") {
        const bus::BoardReport report = bus::boardReport(event);
        m_boards.erase(std::remove_if(m_boards.begin(), m_boards.end(),
                                      [&](const bus::BoardReport& r) {
                                          return r.board == report.board;
                                      }),
                       m_boards.end());
        m_boards.push_back(report);
        std::sort(m_boards.begin(), m_boards.end(),
                  [](const bus::BoardReport& a, const bus::BoardReport& b) {
                      return a.board < b.board;
                  });
    } else if (event.ev == "stats") {
        const bus::BoardStats s = bus::boardStats(event);
        m_stats[s.board] = s;
        showBoards();
    } else if (event.ev == "diagnostics") {
        const bus::BoardDiagnostics d = bus::boardDiagnostics(event);
        m_diagnostics[d.board] = d;
        QString text = tr("Board %1:").arg(d.board);
        if (!d.responded) {
            text += QLatin1Char(' ') + tr("no answer (firmware before 0.5.7?)");
        }
        for (const auto& [name, value] : d.fields) {
            text += QStringLiteral("\n  %1: %2").arg(fromUtf8(name)).arg(value);
        }
        m_details->setPlainText(text);
    } else if (event.ev == "plan") {
        const bus::PlanEntry entry = bus::planEntry(event);
        m_plan[entry.board] = entry;
        showPlan();
    } else if (event.ev == "progress") {
        const int64_t total = event.integer("total", 0);
        m_progress[static_cast<int>(event.integer("board"))] =
            total > 0 ? static_cast<int>(event.integer("sent", 0) * 100 / total) : 100;
        showPlan();
    } else if (event.ev == "updated") {
        const int board = static_cast<int>(event.integer("board"));
        m_updateResults[board] = event.flag("ok") ? QStringLiteral("ok")
                                                  : QString::fromStdString(event.text("error"));
        say(event.flag("ok")
                ? tr("Board %1 took the image; it restarts into it.").arg(board)
                : tr("Board %1 was not updated: %2").arg(board).arg(m_updateResults[board]));
    } else if (event.ev == "back") {
        const int board = static_cast<int>(event.integer("board"));
        m_backVersion[board] = QString::fromStdString(event.text("firmware"));
        say(tr("Board %1 is back with firmware %2 (%3).")
                .arg(board)
                .arg(m_backVersion[board], QString::fromStdString(event.text("lastStart"))));
    } else if (event.ev == "bench") {
        m_bench = bus::bench(event);
        m_benchRunning = true;
        for (const bus::BenchDevice& s : m_bench.switches) {
            m_switchStates[s.number] = s.closed;
        }
        say(tr("The bench runs: %1 switches, %2 coils, %3 lamps.")
                .arg(m_bench.switches.size())
                .arg(m_bench.coils.size())
                .arg(m_bench.lamps.size()));
        showBench();
    } else if (event.ev == "switch") {
        m_switchStates[static_cast<int>(event.integer("number"))] = event.flag("closed");
        showBench();
    } else if (event.ev == "coil") {
        const int number = static_cast<int>(event.integer("number"));
        m_coilsOn[number] = true;
        say(tr("Coil %1 pulsed for %2 ms%3.")
                .arg(number)
                .arg(event.integer("pulseMs"))
                .arg(event.flag("limited") ? tr(" (limited)") : QString()));
        showBench();
    } else if (event.ev == "coilOff") {
        m_coilsOn[static_cast<int>(event.integer("number"))] = false;
        showBench();
    }
}

void BoardsWindow::onCommandDone(qint64 id, bool ok, const QString& message)
{
    if (!ok) {
        fail(message);
    }
    if (id == m_scanId) {
        m_scanId = 0;
        showBoards();
        compare();
        // Their counters and gate, for the table.
        if (ok && !m_benchRunning) {
            m_session->send("stats");
        }
    } else if (id == m_benchId) {
        m_benchId = 0;
        if (!ok) {
            m_benchRunning = false;
        }
    } else if (id == m_updateId) {
        m_updateId = 0;
        if (!ok && m_updateResults[m_updating].isEmpty()) {
            m_updateResults[m_updating] = message;
        }
        showPlan();
        updateNext();
        return;
    }
    if (id == m_closeId) {
        m_closeId = 0;
        m_benchRunning = false;
        m_coilsOn.clear();
        say(tr("The bench stopped; every output is off."));
        showBench();
    }
    updateControls();
}

void BoardsWindow::onFinished(const QString& why)
{
    if (!why.isEmpty()) {
        fail(why);
    }
    m_benchRunning = false;
    m_updating = -1;
    m_updateQueue.clear();
    m_powerWarning->setVisible(false);
    m_status->setText(tr("Not connected"));
    updateControls();
}

void BoardsWindow::refresh()
{
    m_gameFolder.clear();
    compare();
}

void BoardsWindow::compare()
{
    const model::Game* game = m_game();
    std::map<std::string, std::string> shipped;
    if (const QString folder = findFirmwareFolder(loadRunSettings()); !folder.isEmpty()) {
        std::vector<std::string> names;
        for (const QString& name : QDir(folder).entryList({QStringLiteral("*.uf2")}, QDir::Files)) {
            names.push_back(name.toStdString());
        }
        shipped = bus::newestFirmware(names);
    }
    bus::Comparison comparison = game && !m_boards.empty()
                                     ? bus::compareBoards(*game, m_boards, shipped)
                                     : bus::Comparison{};
    const bool changed =
        comparison.issues.size() != m_comparison.issues.size() ||
        !std::equal(comparison.issues.begin(), comparison.issues.end(),
                    m_comparison.issues.begin(),
                    [](const validate::Issue& a, const validate::Issue& b) {
                        return a.message == b.message && a.componentId == b.componentId;
                    });
    m_comparison = std::move(comparison);
    showCompare();
    if (changed) {
        Q_EMIT issuesChanged();
    }
}

void BoardsWindow::showBoards()
{
    m_boardTable->setRowCount(0);
    for (const bus::BoardReport& r : m_boards) {
        if (!r.responded) {
            continue;
        }
        const int row = m_boardTable->rowCount();
        m_boardTable->insertRow(row);
        m_boardTable->setItem(row, 0, cell(QString::number(r.board), r.board));
        m_boardTable->setItem(row, 1, cell(fromUtf8(r.type) +
                                           (r.validated ? QString() : tr(" (not validated)"))));
        m_boardTable->setItem(row, 2, cell(fromUtf8(r.firmware)));
        m_boardTable->setItem(row, 3, cell(fromUtf8(r.buildId)));
        const auto s = m_stats.find(r.board);
        if (s != m_stats.end() && s->second.responded) {
            m_boardTable->setItem(row, 4, cell(fromUtf8(s->second.lastStart)));
            m_boardTable->setItem(row, 5, cell(s->second.powerOn ? tr("on") : tr("off")));
            m_boardTable->setItem(row, 6,
                                  cell(s->second.coinDoorClosed ? tr("closed") : tr("open")));
            m_boardTable->setItem(row, 7, cell(QString::number(s->second.rxFrames)));
            m_boardTable->setItem(row, 8, cell(QString::number(s->second.rxCrcFail)));
        }
    }
    m_boardTable->resizeColumnsToContents();
    int found = 0;
    for (const bus::BoardReport& r : m_boards) {
        found += r.responded ? 1 : 0;
    }
    if (isConnected()) {
        m_status->setText(tr("%1: %n board(s) answer", nullptr, found).arg(m_session->port()));
    }
}

void BoardsWindow::showPlan()
{
    const std::vector<int> selected = selectedNumbers(m_planTable);
    m_planTable->setRowCount(0);
    for (const auto& [board, entry] : m_plan) {
        const int row = m_planTable->rowCount();
        m_planTable->insertRow(row);
        QString type;
        for (const bus::BoardReport& r : m_boards) {
            if (r.board == board) {
                type = fromUtf8(r.type);
            }
        }
        m_planTable->setItem(row, 0, cell(tr("%1 (%2)").arg(board).arg(type), board));
        QString running = fromUtf8(entry.from);
        if (const auto back = m_backVersion.find(board); back != m_backVersion.end()) {
            running = tr("%1, after the update").arg(back->second);
        }
        m_planTable->setItem(row, 1, cell(running));
        m_planTable->setItem(row, 2,
                             cell(entry.to.empty() ? QString()
                                                   : fromUtf8(entry.to) +
                                                         (entry.toBuild.empty()
                                                              ? QString()
                                                              : QLatin1Char('+') +
                                                                    fromUtf8(entry.toBuild))));
        QString what = decisionText(entry.decision);
        if (const auto result = m_updateResults.find(board);
            result != m_updateResults.end() && !result->second.isEmpty()) {
            what = result->second == QLatin1String("ok") ? tr("updated")
                                                         : tr("failed: %1").arg(result->second);
        }
        m_planTable->setItem(row, 3, cell(what));
        auto* bar = new QProgressBar;
        bar->setRange(0, 100);
        const auto p = m_progress.find(board);
        bar->setValue(p == m_progress.end() ? 0 : p->second);
        bar->setVisible(p != m_progress.end());
        m_planTable->setCellWidget(row, 4, bar);
        if (std::find(selected.begin(), selected.end(), board) != selected.end()) {
            m_planTable->selectRow(row);
        }
    }
    m_planTable->resizeColumnsToContents();
}

void BoardsWindow::showBench()
{
    const auto fill = [](QTableWidget* t, const std::vector<bus::BenchDevice>& devices,
                             const std::function<void(int row, const bus::BenchDevice&)>& last) {
        const QSignalBlocker block(t);
        if (t->rowCount() != static_cast<int>(devices.size())) {
            t->setRowCount(0);
            for (const bus::BenchDevice& d : devices) {
                const int row = t->rowCount();
                t->insertRow(row);
                t->setItem(row, 0, cell(QString::number(d.number), d.number));
                t->setItem(row, 1, cell(fromUtf8(d.description)));
            }
        }
        for (int row = 0; row < static_cast<int>(devices.size()); ++row) {
            last(row, devices[static_cast<size_t>(row)]);
        }
    };
    const bus::Bench none;
    const bus::Bench& bench = m_benchRunning ? m_bench : none;
    fill(m_switchTable, bench.switches, [this](int row, const bus::BenchDevice& d) {
        const auto s = m_switchStates.find(d.number);
        const bool closed = s != m_switchStates.end() && s->second;
        m_switchTable->setItem(row, 2, cell(closed ? tr("closed") : tr("open")));
    });
    fill(m_coilTable, bench.coils, [this](int row, const bus::BenchDevice& d) {
        const auto on = m_coilsOn.find(d.number);
        m_coilTable->setItem(row, 2,
                             cell(on != m_coilsOn.end() && on->second
                                      ? tr("on")
                                      : tr("%1 ms").arg(d.pulseMs)));
    });
    fill(m_lampTable, bench.lamps, [this](int row, const bus::BenchDevice&) {
        if (!m_lampTable->item(row, 2)) {
            auto* on = new QTableWidgetItem;
            on->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            on->setCheckState(Qt::Unchecked);
            m_lampTable->setItem(row, 2, on);
        }
    });
}

void BoardsWindow::showCompare()
{
    m_compareTable->setRowCount(0);
    const model::Game* game = m_game();
    for (const bus::BoardRow& r : m_comparison.rows) {
        const int row = m_compareTable->rowCount();
        m_compareTable->insertRow(row);
        m_compareTable->setItem(row, 0, cell(QString::number(r.address), r.address));
        const model::Component* board = game ? game->find(r.componentId) : nullptr;
        m_compareTable->setItem(row, 1,
                                cell(board ? ComponentEditor::componentLabel(*board) : QString(),
                                     fromUtf8(r.componentId)));
        m_compareTable->setItem(row, 2, cell(fromUtf8(r.configuredType)));
        m_compareTable->setItem(row, 3,
                                cell(r.found.responded ? fromUtf8(r.found.type) : QString()));
        m_compareTable->setItem(row, 4, cell(fromUtf8(r.found.firmware)));
        m_compareTable->setItem(row, 5, cell(stateText(r.state)));
    }
    m_compareTable->resizeColumnsToContents();
}

void BoardsWindow::updateControls()
{
    const bool connected = isConnected();
    const bool idle = connected && !isBusy();
    const bool starting = !connected && (m_session->running() || m_simulator->running());
    m_connect->setText(connected || starting ? tr("Disconnect") : tr("Connect"));
    m_port->setEnabled(!connected && !starting);
    m_scan->setEnabled(idle && !m_benchRunning);
    m_diagnose->setEnabled(idle && !m_benchRunning);
    m_check->setEnabled(idle && !m_benchRunning);
    m_updateSelected->setEnabled(idle && !m_benchRunning && !m_plan.empty());
    m_updateAll->setEnabled(idle && !m_benchRunning && !m_plan.empty());
    m_benchButton->setEnabled(connected && m_updating < 0 && m_game() != nullptr);
    m_benchButton->setText(m_benchRunning ? tr("Stop Bench") : tr("Start Bench"));
    m_allOff->setEnabled(m_benchRunning);
    if (!connected && !starting) {
        m_status->setText(tr("Not connected"));
    }
    Q_EMIT stateChanged();
}

void BoardsWindow::say(const QString& line)
{
    m_log->appendPlainText(line);
}

void BoardsWindow::fail(const QString& message)
{
    if (message.isEmpty()) {
        return;
    }
    m_lastError = message;
    say(tr("Error: %1").arg(message));
}

QString BoardsWindow::log() const
{
    return m_log->toPlainText();
}

void BoardsWindow::closeEvent(QCloseEvent* event)
{
    disconnectBus();
    QWidget::closeEvent(event);
}

} // namespace ppucconfig::app
