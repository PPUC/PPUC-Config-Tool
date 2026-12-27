#include "WheelGuard.h"
#include "MainWindow.h"

#include <QAction>
#include <QStandardPaths>
#include <QHBoxLayout>
#include <QCheckBox>
#include <QCommandLinkButton>
#include <QGridLayout>
#include <QGroupBox>
#include <QRadioButton>
#include <functional>
#include <span>
#include <QMimeData>
#include <QGuiApplication>
#include <QClipboard>
#include <QActionGroup>
#include <QSpinBox>
#include <QLineEdit>
#include <QLabel>
#include <QFormLayout>
#include <QComboBox>
#include <QVBoxLayout>
#include <QTextBrowser>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QDialog>
#include <QApplication>
#include <QCloseEvent>
#include <QDockWidget>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QKeySequence>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressDialog>
#include <atomic>
#include <QEventLoop>
#include <QThread>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QFileSystemWatcher>
#include <QToolBar>
#include <QPainter>
#include <QPainterPath>
#include <QTreeWidget>

#include <map>

#include "Appearance.h"
#include "BlocklyRules.h"
#include "ColorEdit.h"
#include "ComponentEditor.h"
#include "edit/Clipboard.h"
#include "edit/VariantImport.h"
#include "HandbookWindow.h"
#include "CollaborationWindow.h"
#include "RulesPlayfieldWindow.h"
#include "Run.h"
#include "PupConvertDialog.h"
#include "runtime/PupConvert.h"
#include "SettingsDialog.h"
#include "TableEditor.h"
#include "Translations.h"
#include "VirtualMachineWindow.h"
#include "BoardsWindow.h"
#include "WiringDiagramWindow.h"
#include "WizardDialog.h"
#include "import/Archive.h"
#include "import/ContentImport.h"
#include "io/TarGz.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/BoardHardware.h"
#include "model/BoardTypes.h"
#include "model/IniPages.h"
#include "model/Lamps.h"
#include "model/Schema.h"
#include "project/AgentFiles.h"
#include "project/ProjectFile.h"
#include "project/TableFolder.h"
#include "project/VariantExport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "runtime/Wiring.h"
#include "vpx/PluginInstall.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;
using value::Value;

namespace {

constexpr int kIdRole = Qt::UserRole;
// An issue's line in a rule's Lua.
constexpr int kLineRole = Qt::UserRole + 3;
// An issue's field.
constexpr int kFieldRole = Qt::UserRole + 9;
// An issue's step of the overview (validate::Step), and whether it is an error.
constexpr int kStepRole = Qt::UserRole + 10;
constexpr int kErrorRole = Qt::UserRole + 11;
// On a part under a heading of its kind: how many characters in front are its number, drawn bold
// ("15" of "15 Shooter Lane").
constexpr int kBoldPrefixRole = Qt::UserRole + 12;
// On a heading ("Rules"): the kind it lists, for its menu.
constexpr int kHeadingRole = Qt::UserRole + 1;
// On a page of the game's settings ("Tilt"): the page.
constexpr int kPageRole = Qt::UserRole + 2;
// On an item of "Tables": the kind it shows.
constexpr int kTableRole = Qt::UserRole + 4;
// On a project's root: the project's serial (MainWindow::OpenProject).
constexpr int kProjectRole = Qt::UserRole + 5;
// On a variant's group of rules ("Effects", "Game Rules"): the role of its rules
// (runtime::kRuleEffect, kRuleGame); the variant is its kIdRole.
constexpr int kRuleRoleRole = Qt::UserRole + 6;
// The open project files, for the next start.
const QString kSessionProjectsKey = QStringLiteral("session/projects");
const QString kSessionActiveKey = QStringLiteral("session/active");
// The clipboard's format for parts of a game (edit/Clipboard.h); its JSON is the text too.
constexpr const char* kPartsMimeType = "application/x-ppuc-config-components";

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

std::filesystem::path toPath(const QString& path)
{
    return io::pathFromUtf8(toUtf8(path));
}

QString fromPath(const std::filesystem::path& path)
{
    return fromUtf8(io::utf8FromPath(path));
}

// What can be added under a component of the kind.
std::vector<ComponentKind> childKinds(ComponentKind kind)
{
    switch (kind) {
    case ComponentKind::Game:
        return {ComponentKind::Board, ComponentKind::Variant, ComponentKind::Rule,
                ComponentKind::Slide};
    case ComponentKind::Variant:
        return {ComponentKind::DipSwitch};
    case ComponentKind::Board:
        return {ComponentKind::Switch, ComponentKind::Output, ComponentKind::LedString,
                ComponentKind::SwitchMatrix, ComponentKind::LampMatrix};
    case ComponentKind::Output:
        return {ComponentKind::PwmEffect};
    case ComponentKind::LedString:
        return {ComponentKind::Led, ComponentKind::LedEffect};
    case ComponentKind::SwitchMatrix:
        return {ComponentKind::MatrixSwitch};
    case ComponentKind::LampMatrix:
        return {ComponentKind::MatrixLamp};
    default:
        return {};
    }
}

// What can be added under this component: an LED string on the PPUC/CPU has effects only.
std::vector<ComponentKind> childKinds(const model::Game& game, const Component& component)
{
    if (model::isOnCpu(game, component)) {
        return {ComponentKind::LedEffect};
    }
    return childKinds(component.kind);
}

// Keys whose change moves a component in the tree or changes what the form offers.
bool changesStructure(const std::string& key)
{
    return key == "board" || key == "type" || key == "ledRole" || key == "string" ||
           key == "output" || key == "matrix" || key == "image" ||
           // A rule's Lua or Blockly: the page shows what goes with it.
           key == "editorMode";
}

// Draws the tree's items as the style does, but an item's first kBoldPrefixRole characters bold:
// a part's number under its heading, to find it by among its names.
class BoldPrefixDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        const int bold = index.data(kBoldPrefixRole).toInt();
        if (bold <= 0) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        const QString text = item.text;
        item.text.clear();
        const QWidget* widget = item.widget;
        const QStyle* style = widget ? widget->style() : QApplication::style();
        // Background, selection, icon: the style's; the text ours, where the style puts it.
        style->drawControl(QStyle::CE_ItemViewItem, &item, painter, widget);
        QRect rect = style->subElementRect(QStyle::SE_ItemViewItemText, &item, widget);
        const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, widget) + 1;
        rect.adjust(margin, 0, -margin, 0);
        const QPalette::ColorGroup group =
            !(item.state & QStyle::State_Enabled) ? QPalette::Disabled
            : (item.state & QStyle::State_Active) ? QPalette::Normal
                                                   : QPalette::Inactive;
        painter->save();
        painter->setPen(item.palette.color(group, (item.state & QStyle::State_Selected)
                                                      ? QPalette::HighlightedText
                                                      : QPalette::Text));
        QFont boldFont = item.font;
        boldFont.setBold(true);
        const QString head = text.left(bold);
        painter->setFont(boldFont);
        painter->drawText(rect, Qt::AlignLeft | Qt::AlignVCenter, head);
        rect.setLeft(rect.left() + QFontMetrics(boldFont).horizontalAdvance(head));
        painter->setFont(item.font);
        painter->drawText(rect, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(item.font).elidedText(text.mid(bold), item.textElideMode,
                                                             rect.width()));
        painter->restore();
    }

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        if (const int bold = index.data(kBoldPrefixRole).toInt(); bold > 0) {
            // As wide as the bold number is wider.
            QStyleOptionViewItem item(option);
            initStyleOption(&item, index);
            QFont boldFont = item.font;
            boldFont.setBold(true);
            const QString head = item.text.left(bold);
            size.rwidth() += QFontMetrics(boldFont).horizontalAdvance(head) -
                             QFontMetrics(item.font).horizontalAdvance(head);
        }
        return size;
    }
};

} // namespace

namespace {
MainWindow* g_lastWindow = nullptr;
} // namespace

std::optional<std::filesystem::path> MainWindow::currentProjectFolder()
{
    if (!g_lastWindow || !g_lastWindow->m_path) {
        return std::nullopt;
    }
    std::error_code code;
    const std::filesystem::path& path = *g_lastWindow->m_path;
    return std::filesystem::is_directory(path, code) ? path : path.parent_path();
}

std::optional<std::filesystem::path> MainWindow::currentProjectPath()
{
    if (!g_lastWindow) {
        return std::nullopt;
    }
    return g_lastWindow->m_path;
}

MainWindow::MainWindow()
{
    g_lastWindow = this;
    // The parts of every page and dialog under headings one can tell apart.
    installSectionHeadings();
    // The wheel scrolls the page, not a field it passes over (WheelGuard.h).
    installWheelGuard();
    auto* splitter = new QSplitter(this);
    m_tree = new QTreeWidget(splitter);
    m_tree->setHeaderHidden(true);
    m_tree->setItemDelegate(new BoldPrefixDelegate(m_tree));
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_stack = new QStackedWidget(splitter);
    m_editor = new ComponentEditor(m_stack);
    m_tableEditor = new TableEditor(m_stack);
    m_stack->addWidget(m_editor);
    m_stack->addWidget(m_tableEditor);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    setCentralWidget(splitter);

    auto* issuesDock = new QDockWidget(tr("Issues"), this);
    issuesDock->setObjectName(QStringLiteral("issues"));
    // Above the list while it shows one step's errors or warnings only: which, and the way back.
    auto* issuesPanel = new QWidget(issuesDock);
    auto* issuesLayout = new QVBoxLayout(issuesPanel);
    issuesLayout->setContentsMargins(0, 0, 0, 0);
    issuesLayout->setSpacing(2);
    m_issueFilterBar = new QWidget(issuesPanel);
    m_issueFilterBar->setObjectName(QStringLiteral("issueFilter"));
    auto* filterLayout = new QHBoxLayout(m_issueFilterBar);
    filterLayout->setContentsMargins(4, 2, 4, 0);
    m_issueFilterLabel = new QLabel(m_issueFilterBar);
    auto* showAllIssues = new QPushButton(tr("Show All Issues"), m_issueFilterBar);
    showAllIssues->setObjectName(QStringLiteral("showAllIssues"));
    connect(showAllIssues, &QPushButton::clicked, this, [this] {
        m_issueFilter.reset();
        applyIssueFilter();
    });
    filterLayout->addWidget(m_issueFilterLabel, 1);
    filterLayout->addWidget(showAllIssues);
    m_issueFilterBar->hide();
    m_issueList = new QListWidget(issuesPanel);
    issuesLayout->addWidget(m_issueFilterBar);
    issuesLayout->addWidget(m_issueList, 1);
    issuesDock->setWidget(issuesPanel);
    m_issuesDock = issuesDock;

    // Changes to the project by another program: the folder's changes, settled for a moment,
    // and the window coming to the front.
    m_diskWatcher = new QFileSystemWatcher(this);
    m_diskTimer = new QTimer(this);
    m_diskTimer->setSingleShot(true);
    m_diskTimer->setInterval(700);
    connect(m_diskTimer, &QTimer::timeout, this, &MainWindow::checkDisk);
    connect(m_diskWatcher, &QFileSystemWatcher::directoryChanged, m_diskTimer,
            qOverload<>(&QTimer::start));
    connect(m_diskWatcher, &QFileSystemWatcher::fileChanged, m_diskTimer,
            qOverload<>(&QTimer::start));
    connect(qApp, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
                if (state == Qt::ApplicationActive) {
                    m_diskTimer->start();
                }
            });
    addDockWidget(Qt::BottomDockWidgetArea, issuesDock);
    resizeDocks({issuesDock}, {140}, Qt::Vertical);

    m_editor->setEditHandler([this](edit::Command command) { applyEdit(std::move(command)); });
    m_tableEditor->setEditHandler(
        [this](edit::Command command) { applyEdit(std::move(command)); });
    connect(m_tableEditor, &TableEditor::openRequested, this,
            [this](const std::string& id) { selectComponent(id); });
    connect(m_editor, &ComponentEditor::openRequested, this,
            [this](const std::string& id) { selectComponent(id); });
    connect(m_editor, &ComponentEditor::wiringDiagramRequested, this,
            &MainWindow::showWiringDiagram);
    connect(m_editor, &ComponentEditor::openPageRequested, this,
            [this](const std::string& id, const std::string& page) {
                // A page of the machine or of a variant; the component itself without one.
                QTreeWidgetItemIterator it(m_tree);
                while (*it) {
                    if (inActive(*it) && toUtf8((*it)->data(0, kIdRole).toString()) == id &&
                        toUtf8((*it)->data(0, kPageRole).toString()) == page &&
                        !(*it)->data(0, kHeadingRole).isValid()) {
                        m_tree->setCurrentItem(*it);
                        m_tree->scrollToItem(*it);
                        return;
                    }
                    ++it;
                }
                selectComponent(id);
            });
    connect(m_editor, &ComponentEditor::stepIssuesRequested, this, [this](int step, bool errors) {
        showStepIssues(static_cast<validate::Step>(step), errors);
    });
    connect(m_editor, &ComponentEditor::playRequested, this, [this](bool vpx) {
        if (vpx) {
            playInVpx();
        } else {
            playWithPpuc();
        }
    });
    // The raw ppuc.ini page comes or goes with Show all settings.
    connect(m_editor, &ComponentEditor::allSettingsChanged, this, [this] {
        rebuildTree();
        refreshEditor();
    });
    connect(m_tableEditor, &TableEditor::duplicateRequested, this,
            [this](const std::vector<std::string>& ids) { duplicateComponents(ids); });
    connect(m_tableEditor, &TableEditor::copyRequested, this,
            [this](const std::vector<std::string>& ids) { copyParts(ids); });
    connect(m_tableEditor, &TableEditor::pasteRequested, this, [this] { pasteParts(); });
    connect(m_tableEditor, &TableEditor::deleteRequested, this,
            [this](const std::vector<std::string>& ids) { deleteComponents(ids, true); });
    connect(m_tree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
                // A part of another project makes that project the active one.
                if (const int project = projectOf(current); project >= 0 && project != m_active) {
                    parkActive();
                    unpark(project);
                    refreshIssues(false);
                    updateTitle();
                    saveSession();
                    m_diskTimer->start();
                }
                if (!m_navigating) {
                    m_navigation.note(placeOf(current));
                }
                refreshEditor();
                updateActions();
            });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &MainWindow::showTreeMenu);
    // An issue is a link to where it can be fixed: one click goes there.
    const auto goToIssue = [this](QListWidgetItem* item) {
        showIssue(toUtf8(item->data(kIdRole).toString()),
                  toUtf8(item->data(kFieldRole).toString()), item->data(kLineRole).toInt());
    };
    connect(m_issueList, &QListWidget::itemClicked, this, goToIssue);
    connect(m_issueList, &QListWidget::itemActivated, this, goToIssue);
    m_issueList->viewport()->setCursor(Qt::PointingHandCursor);

    createMenus();
    resize(1200, 800);
    updateTitle();
    updateActions();
    statusBar()->showMessage(tr("Open a project, or import a game folder."));
}

void MainWindow::createMenus()
{
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New Project"), QKeySequence::New, this, &MainWindow::newProject);
    file->addAction(tr("New Game From the &Manual..."), this, &MainWindow::newGameFromManual);
    file->addAction(tr("&Open..."), QKeySequence::Open, this, &MainWindow::openProjectFile);
    file->addAction(tr("Open Project &Folder..."), this, &MainWindow::openProjectFolder);
    file->addAction(tr("&Import Game Folder..."), this, &MainWindow::importGameFolder);
    file->addAction(tr("Import config-tool &Download (.tar.gz)..."), this,
                    &MainWindow::importDownload);
    file->addAction(tr("Import From config-tool &Content Folder..."), this,
                    &MainWindow::importContent);
    file->addSeparator();
    m_addVariant = file->addAction(tr("Add &Variant From..."), this, &MainWindow::addVariantFrom);
    file->addSeparator();
    file->addAction(tr("&Save"), QKeySequence::Save, this, [this] { save(); });
    file->addAction(tr("Save &As..."), QKeySequence::SaveAs, this, [this] { saveAs(); });
    file->addAction(tr("Save As Project Fo&lder..."), this, [this] { saveAsFolder(); });
    m_closeProject = file->addAction(tr("&Close Project"), QKeySequence::Close, this, [this] {
        if (m_active >= 0) {
            closeProject(m_active);
        }
    });
    file->addSeparator();
    file->addAction(tr("&Export..."), QKeySequence(Qt::CTRL | Qt::Key_E), this,
                    &MainWindow::showExportDialog);
    m_exportStick =
        file->addAction(tr("Export To USB &Stick..."), this, &MainWindow::exportToStick);
    m_collaborate = file->addAction(tr("Work on Rules To&gether..."), this,
                                    &MainWindow::showCollaboration);
    file->addAction(tr("&Wiring (wiring.md)..."), this, &MainWindow::showWiring);
    file->addAction(tr("Wiring &Diagram..."), this, &MainWindow::showWiringDiagram);
    m_writeAgents = file->addAction(tr("Write A&gent Files (AGENTS.md, Skills)..."), this,
                                    [this] { writeAgentFiles(); });
    m_writeAgents->setToolTip(tr("Writes AGENTS.md and the skills for coding agents into the "
                                 "project's repository. The skills are written again; an "
                                 "AGENTS.md there is kept."));
    file->addSeparator();
    // On macOS Qt moves it to the application menu, by its role (set below).
    QAction* settings = file->addAction(tr("Se&ttings..."), QKeySequence::Preferences, this,
                                        &MainWindow::editSettings);
    file->addSeparator();
    QAction* quit = file->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    m_undo = editMenu->addAction(tr("&Undo"), QKeySequence::Undo, this, &MainWindow::undo);
    m_redo = editMenu->addAction(tr("&Redo"), QKeySequence::Redo, this, &MainWindow::redo);
    editMenu->addSeparator();
    // Parts of the game through the clipboard, between windows too. In a text field the keys
    // copy and paste text: the field takes them first.
    m_copy = editMenu->addAction(tr("&Copy"), QKeySequence::Copy, this,
                                 [this] { copyParts(selectedParts()); });
    m_paste = editMenu->addAction(tr("&Paste"), QKeySequence::Paste, this, [this] { pasteParts(); });
    m_duplicate = editMenu->addAction(tr("D&uplicate"), QKeySequence(Qt::CTRL | Qt::Key_D), this,
                                      [this] { duplicateComponents(selectedParts()); });
    m_delete = editMenu->addAction(tr("&Delete"), this, [this] {
        const std::string id = currentId();
        if (!id.empty()) {
            deleteComponent(id);
        }
    });
    // In the tree only: in a form field the key deletes text.
    auto* deleteKey = new QAction(m_tree);
    deleteKey->setShortcuts({QKeySequence::Delete, QKeySequence(Qt::Key_Backspace)});
    deleteKey->setShortcutContext(Qt::WidgetShortcut);
    connect(deleteKey, &QAction::triggered, m_delete, &QAction::trigger);
    m_tree->addAction(deleteKey);

    // Run: a variant with ppuc-pinmame, or a custom game in Visual Pinball X.
    QMenu* run = menuBar()->addMenu(tr("&Run"));
    m_playPpuc = run->addAction(tr("Play With &ppuc-pinmame..."), QKeySequence(Qt::CTRL | Qt::Key_R),
                                this, &MainWindow::playWithPpuc);
    m_playVpx = run->addAction(tr("Play In &Visual Pinball X..."), this, &MainWindow::playInVpx);
    run->addAction(tr("Virtual &Machine..."), this, &MainWindow::showVirtualMachine);
    run->addAction(tr("&Rules on the Playfield..."), this, &MainWindow::showRulesPlayfield);
    run->addAction(tr("&Boards..."), this, &MainWindow::showBoards);
    run->addSeparator();
    run->addAction(tr("&Install PPUC Plugin Into Visual Pinball X..."), this,
                   &MainWindow::installVpxPlugin);

    // Back and forward through what the window showed, as in a web browser (after
    // ColorizingDMD): in the View menu and as the toolbar's first buttons.
    QMenu* view = menuBar()->addMenu(tr("&View"));
    m_back = view->addAction(tr("&Back"), QKeySequence::Back, this, &MainWindow::goBack);
    m_back->setToolTip(tr("Back to what was shown before"));
    m_forward = view->addAction(tr("&Forward"), QKeySequence::Forward, this,
                                &MainWindow::goForward);
    m_forward->setToolTip(tr("Forward again"));
    view->addSeparator();
    QMenu* order = view->addMenu(tr("Sort Parts"));
    connect(order, &QMenu::aboutToShow, this, [this, order] { fillPartOrderMenu(order); });
    fillPartOrderMenu(order);
    auto* toolbar = addToolBar(tr("Navigation"));
    toolbar->setObjectName(QStringLiteral("navigation"));
    toolbar->setMovable(false);
    // Always there: no right-click on it hides it, for there is no way back to it.
    toolbar->toggleViewAction()->setVisible(false);
    toolbar->setContextMenuPolicy(Qt::PreventContextMenu);
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolbar->addAction(m_back);
    toolbar->addAction(m_forward);
    // How the tree sorts a heading's parts, one click away.
    toolbar->addSeparator();
    auto* orderGroup = new QActionGroup(toolbar);
    for (const auto& [key, title] : partOrders()) {
        QAction* button = toolbar->addAction(title, this, [this, key] { setPartOrder(key); });
        button->setData(key);
        button->setToolTip(tr("Sort parts: %1").arg(title));
        button->setCheckable(true);
        button->setChecked(key == partOrder());
        button->setActionGroup(orderGroup);
        m_orderButtons.push_back(button);
    }
    updateArrowIcons();

    // Tools work on files of their own, with or without a project open.
    QMenu* tools = menuBar()->addMenu(tr("&Tools"));
    tools->setObjectName(QStringLiteral("toolsMenu"));
    QAction* convertPup =
        tools->addAction(tr("Convert &PUP Pack for a Machine..."), this, &MainWindow::convertPupPack);
    convertPup->setObjectName(QStringLiteral("convertPupPack"));

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    QAction* handbook = help->addAction(tr("&Handbook"), this, [this] { showHandbook(); });
    handbook->setShortcuts({QKeySequence::HelpContents, QKeySequence(Qt::Key_F1)});
    QAction* about = help->addAction(tr("&About"), this, &MainWindow::showAbout);

    // On macOS Qt moves actions whose text looks like "config", "settings" or "about" into the
    // application menu; "Import config-tool Download" ended up as Preferences there. Only Quit
    // and About belong in that menu.
    const std::function<void(QMenu*)> noRoles = [&noRoles](QMenu* menu) {
        for (QAction* action : menu->actions()) {
            action->setMenuRole(QAction::NoRole);
            if (action->menu()) {
                noRoles(action->menu());
            }
        }
    };
    for (QAction* action : menuBar()->actions()) {
        if (action->menu()) {
            noRoles(action->menu());
        }
    }
    quit->setMenuRole(QAction::QuitRole);
    settings->setMenuRole(QAction::PreferencesRole);
    about->setMenuRole(QAction::AboutRole);
}

MainWindow::~MainWindow()
{
    if (g_lastWindow == this) {
        g_lastWindow = nullptr;
    }
    for (const std::filesystem::path& folder : m_unpacked) {
        std::error_code code;
        std::filesystem::remove_all(folder, code);
    }
}

bool MainWindow::openPath(const QString& path)
{
    if (io::isTarGz(toPath(path))) {
        return openDownload(toPath(path));
    }
    if (dcd::isContentFolder(toPath(path))) {
        return importContentFolder(toPath(path));
    }
    // A project file that is open already is selected, not opened twice.
    for (int index = 0; !m_loadingVariant && index < projectCount(); ++index) {
        const std::optional<std::filesystem::path>& open =
            index == m_active ? m_path : m_projects[static_cast<std::size_t>(index)].path;
        std::error_code code;
        if (open && std::filesystem::equivalent(*open, toPath(path), code)) {
            activateProject(index);
            return true;
        }
    }
    project::OpenResult opened = project::openProject(toPath(path));
    if (!opened.game) {
        showMessages(tr("Cannot Open"), opened.messageTexts);
        return false;
    }
    // A game folder that was imported has no project file yet: Save asks where it goes.
    std::optional<std::filesystem::path> projectPath;
    if (!opened.imported) {
        projectPath = toPath(path);
    }
    setGame(std::move(*opened.game), projectPath, opened.imported || opened.changed);
    if (!opened.messages.empty()) {
        showMessages(opened.imported ? tr("Imported") : tr("Opened"), opened.messageTexts);
    }
    if (!m_loadingVariant && !opened.imported) {
        offerAgentFiles();
    }
    return true;
}

std::optional<std::filesystem::path> MainWindow::projectFolder() const
{
    std::error_code code;
    if (m_path && std::filesystem::is_directory(*m_path, code) &&
        std::filesystem::exists(*m_path / "project" / "manifest.json", code)) {
        return *m_path;
    }
    return std::nullopt;
}

void MainWindow::offerAgentFiles()
{
    const std::optional<std::filesystem::path> folder = projectFolder();
    if (!m_game || !folder || project::hasAgentsFile(*folder)) {
        return;
    }
    // Once per repository: a No is remembered.
    const QString repository = fromPath(project::repositoryOf(*folder));
    QSettings settings;
    const QStringList declined = settings.value(QStringLiteral("agentFiles/declined")).toStringList();
    if (declined.contains(repository)) {
        return;
    }
    // Not modal for the application: the project is open and can be worked on meanwhile.
    auto* box = new QMessageBox(
        QMessageBox::Question, tr("Write AGENTS.md?"),
        tr("%1 has no AGENTS.md yet. Write AGENTS.md and the skills there? They tell coding "
           "agents (Claude Code and others) how the project fits together. Nothing that is "
           "there is overwritten, and you are not asked again.")
            .arg(QDir::toNativeSeparators(repository)),
        QMessageBox::Yes | QMessageBox::No, this);
    box->setObjectName(QStringLiteral("agentFilesOffer"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::WindowModal);
    const std::string title = m_game->title();
    const std::filesystem::path projectFolder = *folder;
    connect(box, &QMessageBox::finished, this, [this, box, title, projectFolder, repository] {
        if (box->clickedButton() == box->button(QMessageBox::Yes)) {
            const project::AgentWrite written = project::writeProjectAgentFiles(projectFolder, title, false);
            if (!written.ok()) {
                QMessageBox::warning(this, tr("Cannot Write"), fromUtf8(written.error));
                return;
            }
            statusBar()->showMessage(tr("Wrote AGENTS.md and the skills into %1.")
                                         .arg(QDir::toNativeSeparators(repository)),
                                     8000);
            return;
        }
        QSettings settings;
        QStringList declined = settings.value(QStringLiteral("agentFiles/declined")).toStringList();
        declined << repository;
        settings.setValue(QStringLiteral("agentFiles/declined"), declined);
    });
    box->open();
}

bool MainWindow::writeAgentFiles()
{
    const std::optional<std::filesystem::path> folder = projectFolder();
    if (!m_game || !folder) {
        QMessageBox::information(this, tr("Write Agent Files"),
                                 tr("The agent files go into the repository of a project folder. "
                                    "Save the project as a project folder first (File -> Save As "
                                    "Project Folder)."));
        return false;
    }
    const project::AgentWrite written = project::writeProjectAgentFiles(*folder, m_game->title(), true);
    if (!written.ok()) {
        QMessageBox::warning(this, tr("Cannot Write"), fromUtf8(written.error));
        return false;
    }
    QStringList kept;
    for (const std::string& path : written.kept) {
        kept << fromUtf8(path);
    }
    const QString repository = QDir::toNativeSeparators(fromPath(project::repositoryOf(*folder)));
    statusBar()->showMessage(
        kept.isEmpty()
            ? tr("Wrote AGENTS.md and the skills into %1.").arg(repository)
            : tr("Wrote the skills into %1; kept %2.").arg(repository, kept.join(QStringLiteral(", "))),
        8000);
    return true;
}

bool MainWindow::isModified() const
{
    return m_game && m_history.isModified();
}

bool MainWindow::changedOnDisk() const
{
    if (!m_game || !m_path || m_diskStamp.empty()) {
        return false;
    }
    const std::string now = project::diskStamp(*m_path);
    return !now.empty() && now != m_diskStamp;
}

void MainWindow::watchDisk()
{
    if (!m_diskWatcher) {
        return;
    }
    const QStringList watched = m_diskWatcher->files() + m_diskWatcher->directories();
    if (!watched.isEmpty()) {
        m_diskWatcher->removePaths(watched);
    }
    if (!m_path) {
        return;
    }
    // A project file is replaced when saved: its folder is watched, and the file. A project
    // folder: project/ and every folder in it.
    QStringList paths;
    std::error_code code;
    if (std::filesystem::is_regular_file(*m_path, code)) {
        paths << fromPath(*m_path) << fromPath(m_path->parent_path());
    } else if (const std::filesystem::path folder = *m_path / "project";
               std::filesystem::is_directory(folder, code)) {
        paths << fromPath(folder);
        for (auto it = std::filesystem::recursive_directory_iterator(folder, code);
             !code && it != std::filesystem::recursive_directory_iterator(); it.increment(code)) {
            if (it->is_directory(code)) {
                paths << fromPath(it->path());
            }
        }
    }
    if (!paths.isEmpty()) {
        m_diskWatcher->addPaths(paths);
    }
}

MainWindow::DiskAnswer MainWindow::askAboutDisk(bool saving)
{
    ++m_diskQuestions;
    if (m_diskAnswer) {
        return *m_diskAnswer;
    }
    const QString where = m_path ? fromPath(*m_path) : QString();
    QMessageBox box(QMessageBox::Warning, tr("Changed Outside the Tool"), QString(),
                    QMessageBox::NoButton, this);
    box.setObjectName(QStringLiteral("changedOnDisk"));
    QPushButton* reload = box.addButton(tr("Reload"), QMessageBox::AcceptRole);
    QPushButton* overwrite = nullptr;
    QPushButton* keep = nullptr;
    if (saving) {
        box.setText(tr("%1 was changed by another program since it was opened or saved here.")
                        .arg(where));
        box.setInformativeText(
            tr("Saving writes this window's version over those changes. Reload takes the "
               "changes and loses the edits made here since."));
        overwrite = box.addButton(tr("Save Over Them"), QMessageBox::DestructiveRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Cancel);
    } else {
        box.setText(tr("%1 was changed by another program since it was opened or saved here.")
                        .arg(where));
        box.setInformativeText(
            isModified() ? tr("Reload takes the changes and loses the edits made here that are "
                              "not saved. Keep This Version goes on with this window's; Save "
                              "then asks before it writes over the changes.")
                         : tr("Reload takes the changes. Keep This Version goes on with this "
                              "window's; Save then asks before it writes over the changes."));
        keep = box.addButton(tr("Keep This Version"), QMessageBox::RejectRole);
        box.setDefaultButton(isModified() ? keep : reload);
    }
    box.exec();
    const QAbstractButton* clicked = box.clickedButton();
    if (clicked == reload) {
        return DiskAnswer::Reload;
    }
    if (overwrite && clicked == overwrite) {
        return DiskAnswer::Overwrite;
    }
    if (keep && clicked == keep) {
        return DiskAnswer::Keep;
    }
    return saving ? DiskAnswer::Cancel : DiskAnswer::Keep;
}

void MainWindow::checkDisk()
{
    // Not while this window saves: its own writes are no other program's, and the folder's
    // state is taken again once all of them, the table folders' too, are done (saveTo()). The
    // save handles the events at each step, so the watcher's timer and the window coming to the
    // front reach here meanwhile.
    if (m_saving || m_askingDisk || !m_game || !m_path || m_diskStamp.empty()) {
        return;
    }
    const std::string now = project::diskStamp(*m_path);
    if (now.empty() || now == m_diskStamp || now == m_ignoredStamp) {
        // The watcher may have lost folders made since (a new rule's folder): watched again.
        watchDisk();
        return;
    }
    m_askingDisk = true;
    const DiskAnswer answer = askAboutDisk(false);
    m_askingDisk = false;
    if (answer == DiskAnswer::Reload) {
        reloadFromDisk();
    } else {
        m_ignoredStamp = now;
        watchDisk();
    }
}

bool MainWindow::reloadFromDisk()
{
    if (!m_game || !m_path) {
        return false;
    }
    project::OpenResult opened = project::openProject(*m_path);
    if (!opened.game) {
        showMessages(tr("Cannot Reload"), opened.messageTexts);
        return false;
    }
    const std::string shown = currentId();
    const std::string page = currentPage();
    m_game = std::move(*opened.game);
    m_history.clear(opened.changed);
    m_diskStamp = project::diskStamp(*m_path);
    m_ignoredStamp.clear();
    watchDisk();
    refreshIssues();
    if (!shown.empty() && m_game->find(shown)) {
        selectComponent(shown);
        if (!page.empty()) {
            selectPage(page);
        }
    } else if (QTreeWidgetItem* root = rootOf(m_active)) {
        m_tree->setCurrentItem(root);
    }
    refreshEditor();
    updateTitle();
    updateActions();
    statusBar()->showMessage(tr("Reloaded: the changes made outside the tool are here."), 5000);
    if (!opened.messages.empty()) {
        showMessages(tr("Reloaded"), opened.messageTexts);
    }
    return true;
}

void MainWindow::applyEdit(edit::Command command)
{
    if (!m_game || command.isEmpty()) {
        return;
    }
    // The key a form edit changed is in its merge key, "<id>/<key>".
    std::string key;
    const std::size_t slash = command.mergeKey.find('/');
    if (slash != std::string::npos) {
        key = command.mergeKey.substr(slash + 1);
    }
    const bool structural = command.mergeKey.empty() || changesStructure(key);
    // An LED string's segment LEDs follow its segments and LEDs, in the same step.
    command = edit::withSegmentLeds(*m_game, std::move(command));
    // A board's first switch makes it polled, unless polling was chosen (withPolledBoards).
    command = edit::withPolledBoards(*m_game, std::move(command));
    m_history.apply(*m_game, std::move(command));
    afterEdit(structural ? std::string("*") : key);
}

void MainWindow::undo()
{
    if (m_game && m_history.canUndo()) {
        m_history.undo(*m_game);
        afterEdit("*");
    }
}

void MainWindow::redo()
{
    if (m_game && m_history.canRedo()) {
        m_history.redo(*m_game);
        afterEdit("*");
    }
}

void MainWindow::afterEdit(const std::string& changedKey)
{
    rebuildTree();
    refreshIssues();
    updateTitle();
    updateActions();
    // The form is rebuilt for an edit it did not make itself (undo, the tree's menu), or one
    // that changes what it offers (another board has other connectors). Later, not from inside
    // the signal of the widget that made the edit.
    if (m_wiringDiagram) {
        m_wiringDiagram->refresh();
    }
    if (m_virtualMachine) {
        m_virtualMachine->refresh();
    }
    if (m_rulesPlayfield) {
        m_rulesPlayfield->refreshLater();
    }
    if (m_boards) {
        m_boards->refresh();
    }
    if (changedKey == "*") {
        QTimer::singleShot(0, this, [this] { refreshEditor(); });
    } else {
        m_editor->setIssues(m_issues);
        m_tableEditor->setIssues(m_issues);
    }
}

std::string MainWindow::addComponent(ComponentKind kind, const std::string& parentId)
{
    if (!m_game) {
        return {};
    }
    std::string id;
    applyEdit(edit::addComponent(*m_game, kind, parentId, &id));
    selectComponent(id);
    return id;
}

std::string MainWindow::addRule(const std::string& variantId, const std::string& role, bool blocks)
{
    if (!m_game) {
        return {};
    }
    std::string id;
    edit::Command command = edit::addComponent(*m_game, ComponentKind::Rule, m_game->game().id, &id);
    if (command.changes.size() == 1) {
        Value& fields = command.changes.front().after.fields;
        if (!role.empty()) {
            fields.set("role", Value::string(role));
        }
        if (blocks) {
            fields.set("editorMode", Value::string("blockly"));
            command.changes.front().after.attachments["blockly.json"] = "{}";
            command.changes.front().after.attachments["lua"] = "";
        }
        if (!variantId.empty()) {
            Value variants = Value::list();
            variants.push(Value::string(variantId));
            fields.set("variants", std::move(variants));
        }
    }
    applyEdit(std::move(command));
    selectComponent(id);
    return id;
}

bool MainWindow::deleteComponent(const std::string& id, bool ask)
{
    if (!m_game) {
        return false;
    }
    edit::Command command = edit::removeComponent(*m_game, id);
    if (command.isEmpty()) {
        return false;
    }
    if (ask) {
        int erased = 0;
        for (const edit::Change& change : command.changes) {
            erased += change.type == edit::Change::Type::Erase ? 1 : 0;
        }
        const Component* component = m_game->find(id);
        const QString what = ComponentEditor::componentLabel(*component);
        const QString question =
            erased > 1 ? tr("Delete %1 and the %n thing(s) that belong to it?", nullptr, erased - 1)
                             .arg(what)
                       : tr("Delete %1?").arg(what);
        if (QMessageBox::question(this, tr("Delete"), question) != QMessageBox::Yes) {
            return false;
        }
    }
    applyEdit(std::move(command));
    return true;
}

bool MainWindow::deleteComponents(const std::vector<std::string>& ids, bool ask)
{
    if (!m_game || ids.empty()) {
        return false;
    }
    if (ids.size() == 1) {
        return deleteComponent(ids.front(), ask);
    }
    // Each removal from the game as the ones before it leave it.
    model::Game scratch = *m_game;
    std::vector<edit::Command> commands;
    int erased = 0;
    for (const std::string& id : ids) {
        edit::Command command = edit::removeComponent(scratch, id);
        if (command.isEmpty()) {
            continue;
        }
        for (const edit::Change& change : command.changes) {
            erased += change.type == edit::Change::Type::Erase ? 1 : 0;
        }
        edit::applyChanges(scratch, command, false);
        commands.push_back(std::move(command));
    }
    if (commands.empty()) {
        return false;
    }
    if (ask &&
        QMessageBox::question(
            this, tr("Delete"),
            erased > static_cast<int>(commands.size())
                ? tr("Delete %n part(s) and what belongs to them (%1 in all)?", nullptr,
                     static_cast<int>(commands.size()))
                      .arg(erased)
                : tr("Delete %n part(s)?", nullptr, static_cast<int>(commands.size()))) !=
            QMessageBox::Yes) {
        return false;
    }
    applyEdit(edit::combine(tr("Delete %n", nullptr, static_cast<int>(commands.size()))
                                .toStdString(),
                            std::move(commands)));
    return true;
}

std::vector<std::string> MainWindow::duplicateComponents(const std::vector<std::string>& ids)
{
    std::vector<std::string> copies;
    if (!m_game) {
        return copies;
    }
    applyEdit(edit::duplicateComponents(*m_game, ids, &copies));
    // After the table was shown again.
    QTimer::singleShot(0, this, [this, copies] { m_tableEditor->selectIds(copies); });
    return copies;
}

void MainWindow::selectTable(ComponentKind kind)
{
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if (inActive(*it) && (*it)->data(0, kTableRole).isValid() &&
            static_cast<ComponentKind>((*it)->data(0, kTableRole).toInt()) == kind) {
            if ((*it)->parent()) {
                (*it)->parent()->setExpanded(true);
            }
            m_tree->setCurrentItem(*it);
            return;
        }
        ++it;
    }
}

std::optional<ComponentKind> MainWindow::currentTable() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    // The machine's Boards: its boards as a table.
    if (item && item->data(0, kHeadingRole).isValid() &&
        static_cast<ComponentKind>(item->data(0, kHeadingRole).toInt()) == ComponentKind::Board) {
        return ComponentKind::Board;
    }
    if (!item || !item->data(0, kTableRole).isValid()) {
        return std::nullopt;
    }
    return static_cast<ComponentKind>(item->data(0, kTableRole).toInt());
}

void MainWindow::updateGameColors()
{
    std::map<QString, int> counts;
    if (m_game) {
        for (const Component* led : m_game->ofKind(ComponentKind::Led)) {
            if (model::mixesLamps(led->fields)) {
                continue;
            }
            const QString color = fromUtf8(model::textField(led->fields, "color")).toUpper();
            if (ColorEdit::toColor(color).isValid()) {
                ++counts[color];
            }
        }
    }
    std::vector<std::pair<QString, int>> sorted(counts.begin(), counts.end());
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& a, const auto& b) { return a.second > b.second; });
    QStringList colors;
    for (const auto& [color, count] : sorted) {
        colors << color;
    }
    ColorEdit::setGameColors(colors);
}

void MainWindow::selectPage(const std::string& page, const std::string& id)
{
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if (inActive(*it) && toUtf8((*it)->data(0, kPageRole).toString()) == page &&
            (id.empty() || toUtf8((*it)->data(0, kIdRole).toString()) == id)) {
            m_tree->setCurrentItem(*it);
            m_tree->scrollToItem(*it);
            return;
        }
        ++it;
    }
}

void MainWindow::showIssue(const std::string& issueId, const std::string& field, int line)
{
    if (!m_game) {
        return;
    }
    const std::string id = issueId.empty() ? m_game->game().id : issueId;
    const Component* component = m_game->find(id);
    if (!component) {
        return;
    }
    // The page with the field: a game's or a variant's settings are on pages.
    const std::string page = ComponentEditor::pageOfField(*component, field);
    // A page or field only Show all settings shows: switched on.
    const auto findPage = [&]() -> QTreeWidgetItem* {
        QTreeWidgetItemIterator it(m_tree);
        while (*it) {
            if (inActive(*it) && toUtf8((*it)->data(0, kIdRole).toString()) == id &&
                (page.empty() ? !(*it)->data(0, kPageRole).isValid()
                              : toUtf8((*it)->data(0, kPageRole).toString()) == page) &&
                !(*it)->data(0, kHeadingRole).isValid()) {
                return *it;
            }
            ++it;
        }
        return nullptr;
    };
    const auto showAll = [this] {
        QSettings().setValue(QStringLiteral("editor/allSettings"), true);
        rebuildTree();
    };
    QTreeWidgetItem* item = findPage();
    if (!item && !ComponentEditor::showAllSettings()) {
        showAll();
        item = findPage();
    }
    if (!item) {
        return;
    }
    // Already shown: its form may predate Show all settings.
    const bool already = m_tree->currentItem() == item;
    m_tree->setCurrentItem(item);
    m_tree->scrollToItem(item);
    if (already) {
        refreshEditor();
    }
    if (line > 0) {
        m_editor->showLuaLine(line);
        return;
    }
    if (field.empty()) {
        return;
    }
    if (!m_editor->focusField(fromUtf8(field)) && !ComponentEditor::showAllSettings()) {
        showAll();
        refreshEditor();
        m_editor->focusField(fromUtf8(field));
    }
}

void MainWindow::selectComponent(const std::string& id)
{
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if (inActive(*it) && toUtf8((*it)->data(0, kIdRole).toString()) == id &&
            !(*it)->data(0, kPageRole).isValid()) {
            m_tree->setCurrentItem(*it);
            m_tree->scrollToItem(*it);
            return;
        }
        ++it;
    }
}

std::string MainWindow::placeOf(const QTreeWidgetItem* item) const
{
    const int project = projectOf(item);
    if (project < 0) {
        return {};
    }
    const std::string key = itemKey(item);
    return key.empty() ? std::string()
                       : std::to_string(m_projects[static_cast<std::size_t>(project)].serial) +
                             "/" + key;
}

std::string MainWindow::itemKey(const QTreeWidgetItem* item) const
{
    if (!item) {
        return {};
    }
    if (const QVariant page = item->data(0, kPageRole); page.isValid()) {
        return "p:" + toUtf8(item->data(0, kIdRole).toString()) + "/" + toUtf8(page.toString());
    }
    if (const QVariant table = item->data(0, kTableRole); table.isValid()) {
        return "t:" + std::to_string(table.toInt());
    }
    if (const QVariant heading = item->data(0, kHeadingRole); heading.isValid()) {
        // A variant's group of rules: the variant and the role too.
        if (const QVariant role = item->data(0, kRuleRoleRole); role.isValid()) {
            return "h:" + std::to_string(heading.toInt()) + "/" +
                   toUtf8(item->data(0, kIdRole).toString()) + "/" + toUtf8(role.toString());
        }
        // A string's effects: the string too.
        const QString owner = item->data(0, kIdRole).toString();
        return "h:" + std::to_string(heading.toInt()) +
               (owner.isEmpty() ? std::string() : "/" + toUtf8(owner));
    }
    const std::string id = toUtf8(item->data(0, kIdRole).toString());
    return id.empty() ? std::string() : "c:" + id;
}

QTreeWidgetItem* MainWindow::itemOf(const std::string& place) const
{
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if (placeOf(*it) == place) {
            return *it;
        }
        ++it;
    }
    return nullptr;
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange ||
        event->type() == QEvent::ThemeChange) {
        updateArrowIcons();
        // The tree's greyed items take their colour from the palette when they are made.
        if (event->type() != QEvent::StyleChange) {
            rebuildTree();
        }
    }
}

void MainWindow::updateArrowIcons()
{
    if (!m_back) {
        return;
    }
    auto arrow = [this](bool back) {
        QIcon icon;
        for (const QIcon::Mode mode : {QIcon::Normal, QIcon::Disabled}) {
            QColor color = palette().color(
                mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active,
                QPalette::WindowText);
            if (mode == QIcon::Disabled) {
                color.setAlphaF(0.35);
            }
            for (const int size : {16, 32, 48}) {
                QPixmap pixmap(size, size);
                pixmap.fill(Qt::transparent);
                QPainter painter(&pixmap);
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setPen(QPen(color, size / 8.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const double s = size;
                QPainterPath path;
                // A chevron with a shaft: "<-" or "->".
                if (back) {
                    path.moveTo(s * 0.45, s * 0.22);
                    path.lineTo(s * 0.18, s * 0.5);
                    path.lineTo(s * 0.45, s * 0.78);
                    path.moveTo(s * 0.2, s * 0.5);
                    path.lineTo(s * 0.82, s * 0.5);
                } else {
                    path.moveTo(s * 0.55, s * 0.22);
                    path.lineTo(s * 0.82, s * 0.5);
                    path.lineTo(s * 0.55, s * 0.78);
                    path.moveTo(s * 0.8, s * 0.5);
                    path.lineTo(s * 0.18, s * 0.5);
                }
                painter.drawPath(path);
                painter.end();
                icon.addPixmap(pixmap, mode);
            }
        }
        return icon;
    };
    m_back->setIcon(arrow(true));
    m_forward->setIcon(arrow(false));
    // The sort buttons: "1 9" and "A Z" beside a downward arrow (by number, by name).
    const auto sortIcon = [this](const QString& order) {
        QIcon icon;
        const QColor color = palette().color(QPalette::Active, QPalette::WindowText);
        for (const int size : {16, 32, 48}) {
            QPixmap pixmap(size, size);
            pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);
            painter.setRenderHint(QPainter::Antialiasing);
            const double s = size;
            painter.setPen(QPen(color, s / 10.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const bool byName = order == QLatin1String("name");
            QFont font = painter.font();
            font.setPixelSize(std::max(6, static_cast<int>(s * 0.42)));
            font.setBold(true);
            painter.setFont(font);
            const QRectF top(0, 0, s * 0.6, s * 0.5);
            const QRectF bottom(0, s * 0.5, s * 0.6, s * 0.5);
            painter.drawText(top, Qt::AlignCenter,
                             byName ? QStringLiteral("A") : QStringLiteral("1"));
            painter.drawText(bottom, Qt::AlignCenter,
                             byName ? QStringLiteral("Z") : QStringLiteral("9"));
            QPainterPath path;
            path.moveTo(s * 0.78, s * 0.15);
            path.lineTo(s * 0.78, s * 0.85);
            path.moveTo(s * 0.64, s * 0.7);
            path.lineTo(s * 0.78, s * 0.85);
            path.lineTo(s * 0.92, s * 0.7);
            painter.drawPath(path);
            painter.end();
            icon.addPixmap(pixmap);
        }
        return icon;
    };
    for (QAction* button : m_orderButtons) {
        button->setIcon(sortIcon(button->data().toString()));
    }
}

void MainWindow::goBack()
{
    goBackOrForward(true);
}

void MainWindow::goForward()
{
    goBackOrForward(false);
}

void MainWindow::goBackOrForward(bool back)
{
    const auto exists = [this](const std::string& place) { return itemOf(place) != nullptr; };
    const std::optional<std::string> place =
        back ? m_navigation.back(exists) : m_navigation.forward(exists);
    if (QTreeWidgetItem* item = place ? itemOf(*place) : nullptr) {
        m_navigating = true;
        for (QTreeWidgetItem* parent = item->parent(); parent; parent = parent->parent()) {
            parent->setExpanded(true);
        }
        m_tree->setCurrentItem(item);
        m_tree->scrollToItem(item);
        m_navigating = false;
    }
    updateActions();
}

void MainWindow::convertPupPack()
{
    PupConvertDialog dialog(this);
    dialog.exec();
}

void MainWindow::editSettings()
{
    SettingsDialog dialog(loadTheme(), loadLanguage(), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    saveRunSettings(dialog.runSettings());
    if (dialog.theme() != loadTheme()) {
        saveTheme(dialog.theme());
        applyTheme(dialog.theme());
    }
    if (dialog.language() != loadLanguage()) {
        saveLanguage(dialog.language());
        QMessageBox::information(this, tr("Language"),
                                 tr("The language changes when the tool is started again."));
    }
}

std::string MainWindow::currentPage() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    return item ? toUtf8(item->data(0, kPageRole).toString()) : std::string();
}

std::filesystem::path MainWindow::tableFolderOf(const std::string& variantId) const
{
    const Component* variant = m_game ? m_game->find(variantId) : nullptr;
    if (!m_path || !variant || variant->kind != ComponentKind::Variant) {
        return {};
    }
    return project::tablesFolder(*m_path) /
           io::pathFromUtf8(project::tableFolderName(*m_game, *variant));
}

std::string MainWindow::currentId() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    // A heading is no part, even a variant's group of rules that carries the variant's ID.
    if (!item || item->data(0, kHeadingRole).isValid()) {
        return {};
    }
    return toUtf8(item->data(0, kIdRole).toString());
}

QString MainWindow::partOrder()
{
    const QString order = QSettings().value(QStringLiteral("tree/partOrder")).toString();
    return order == QLatin1String("name") ? order : QStringLiteral("number");
}

void MainWindow::setPartOrder(const QString& order)
{
    QSettings().setValue(QStringLiteral("tree/partOrder"), order);
    for (QAction* button : m_orderButtons) {
        button->setChecked(button->data().toString() == partOrder());
    }
    rebuildTree();
}

std::vector<std::pair<QString, QString>> MainWindow::partOrders()
{
    return {
        {QStringLiteral("number"), tr("By Number")},
        {QStringLiteral("name"), tr("By Name")},
    };
}

void MainWindow::fillPartOrderMenu(QMenu* menu)
{
    menu->clear();
    auto* choices = new QActionGroup(menu);
    const QString current = partOrder();
    for (const auto& [order, title] : partOrders()) {
        QAction* action = menu->addAction(title, this, [this, order] { setPartOrder(order); });
        action->setCheckable(true);
        action->setChecked(order == current);
        action->setActionGroup(choices);
    }
}

void MainWindow::showTreeMenu(const QPoint& position)
{
    QTreeWidgetItem* item = m_tree->itemAt(position);
    if (!item) {
        return;
    }
    // The menu acts on the item's project.
    if (!inActive(item)) {
        m_tree->setCurrentItem(item);
    }
    if (!m_game) {
        return;
    }
    if (!item->parent()) {
        QMenu menu(this);
        for (const ComponentKind kind : childKinds(ComponentKind::Game)) {
            menu.addAction(tr("Add %1").arg(ComponentEditor::kindTitle(kind)), this,
                           [this, kind] { addComponent(kind, m_game->game().id); });
        }
        menu.addSeparator();
        menu.addAction(tr("Paste"), this, [this, item] {
            m_tree->setCurrentItem(item);
            pasteParts();
        });
        menu.addSeparator();
        menu.addAction(tr("Save"), this, [this] { save(); });
        menu.addAction(tr("Close Project"), this, [this] { closeProject(m_active); });
        menu.exec(m_tree->viewport()->mapToGlobal(position));
        return;
    }
    // The machine adds boards and slides; another page adds nothing.
    const bool machinePage = item->data(0, kPageRole).toString() == QLatin1String("machine");
    if (item->data(0, kPageRole).isValid() && !machinePage) {
        return;
    }
    const std::string id = toUtf8(item->data(0, kIdRole).toString());
    // A variant's group of rules carries the variant's ID, but stands for its rules.
    const Component* component =
        id.empty() || item->data(0, kHeadingRole).isValid() ? nullptr : m_game->find(id);
    std::vector<ComponentKind> kinds;
    std::string parent = id;
    if (machinePage) {
        kinds = {ComponentKind::Board, ComponentKind::Slide};
        component = nullptr;
    } else if (component) {
        kinds = childKinds(*m_game, *component);
    } else if (item->data(0, kHeadingRole).isValid()) {
        // A heading ("Rules") adds what it lists, to the game; a string's "Effects" to the string.
        kinds = {static_cast<ComponentKind>(item->data(0, kHeadingRole).toInt())};
        parent = id.empty() ? m_game->game().id : id;
    }
    QMenu menu(this);
    const QVariant ruleRole = item->data(0, kRuleRoleRole);
    for (const ComponentKind kind : kinds) {
        if (ruleRole.isValid()) {
            // A rule of this variant, of the group's role.
            menu.addAction(tr("Add %1").arg(ComponentEditor::kindTitle(kind)), this,
                           [this, id, role = toUtf8(ruleRole.toString())] { addRule(id, role); });
            menu.addAction(tr("Add Rule With Blocks"), this,
                           [this, id, role = toUtf8(ruleRole.toString())] {
                               addRule(id, role, true);
                           });
            continue;
        }
        menu.addAction(tr("Add %1").arg(ComponentEditor::kindTitle(kind)), this,
                       [this, kind, parent] { addComponent(kind, parent); });
        if (kind == ComponentKind::Rule) {
            menu.addAction(tr("Add Rule With Blocks"), this, [this] { addRule({}, {}, true); });
        }
    }
    // On a string, and on its LEDs heading.
    const bool ledHeading =
        item->data(0, kHeadingRole).isValid() && !id.empty() &&
        static_cast<ComponentKind>(item->data(0, kHeadingRole).toInt()) == ComponentKind::Led;
    const Component* string = m_game->find(id);
    const bool singleLeds = !string || !model::isOnCpu(*m_game, *string);
    if (((component && component->kind == ComponentKind::LedString) || ledHeading) && singleLeds) {
        menu.addAction(tr("Add GI Run..."), this, [this, id] { showLedRunDialog(id); });
    }
    if (item->data(0, kHeadingRole).isValid()) {
        const auto kind = static_cast<ComponentKind>(item->data(0, kHeadingRole).toInt());
        if (kind == ComponentKind::Rule || kind == ComponentKind::Slide) {
            menu.addAction(tr("Order..."), this, [this, kind] { showOrderDialog(kind); });
        }
        // A board's headings and a string's LEDs: sorted as chosen.
        const Component* owner = id.empty() ? nullptr : m_game->find(id);
        if (owner && kind != ComponentKind::LedEffect &&
            (owner->kind == ComponentKind::Board || owner->kind == ComponentKind::LedString)) {
            fillPartOrderMenu(menu.addMenu(tr("Sort Parts")));
        }
    }
    if (!menu.isEmpty()) {
        menu.addSeparator();
    }
    if (component && component->kind != ComponentKind::Game) {
        menu.addAction(tr("Copy"), this, [this, id] { copyParts({id}); });
    }
    menu.addAction(tr("Paste"), this, [this, item] {
        m_tree->setCurrentItem(item);
        pasteParts();
    });
    if (component && component->kind != ComponentKind::Game) {
        menu.addAction(tr("Duplicate"), this, [this, id] { duplicateComponents({id}); });
        menu.addSeparator();
        menu.addAction(tr("Delete"), this, [this, id] { deleteComponent(id); });
    }
    if (!menu.isEmpty()) {
        menu.exec(m_tree->viewport()->mapToGlobal(position));
    }
}

bool MainWindow::addLedRun(const std::string& stringId, const edit::LedRun& run)
{
    if (!m_game) {
        return false;
    }
    text::Message error;
    edit::Command command = edit::addLedRun(*m_game, stringId, run, nullptr, &error);
    if (command.isEmpty()) {
        showMessages(tr("Cannot Add"), {error});
        return false;
    }
    applyEdit(std::move(command));
    return true;
}

void MainWindow::orderComponents(const std::vector<std::string>& ids)
{
    if (m_game) {
        applyEdit(edit::reorder(*m_game, ids));
    }
}

void MainWindow::showLedRunDialog(const std::string& stringId)
{
    const Component* string = m_game ? m_game->find(stringId) : nullptr;
    if (!string) {
        return;
    }
    // What the string has, so the run goes where it is free.
    std::vector<int64_t> taken;
    for (const Component* led : m_game->childrenOf(stringId, ComponentKind::Led)) {
        if (model::textField(led->fields, "ledRole") != "segment") {
            taken.push_back(model::intField(led->fields, "ledNumber"));
        }
    }
    std::sort(taken.begin(), taken.end());
    int64_t firstFree = 0;
    while (std::binary_search(taken.begin(), taken.end(), firstFree)) {
        ++firstFree;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Add GI Run to %1").arg(ComponentEditor::componentLabel(*string)));
    auto* form = new QFormLayout(&dialog);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto* note = new QLabel(
        tr("A run of LEDs in one go: every position from the first to the last, each named after "
           "its position. The string has %1 LEDs; %2 are taken.")
            .arg(model::intField(string->fields, "amount"))
            .arg(taken.size()),
        &dialog);
    note->setWordWrap(true);
    form->addRow(note);
    // Positions counted from 1, as everywhere in the tool; edit::LedRun's from 0.
    auto* first = new QSpinBox(&dialog);
    first->setRange(1, 1024);
    first->setValue(static_cast<int>(firstFree) + 1);
    auto* last = new QSpinBox(&dialog);
    last->setRange(1, 1024);
    last->setValue(static_cast<int>(firstFree) + 10);
    auto* number = new QSpinBox(&dialog);
    number->setRange(0, 65535);
    number->setValue(1);
    auto* color = new ColorEdit(&dialog);
    color->setColor(QStringLiteral("FFFFFF"));
    auto* name = new QLineEdit(QStringLiteral("GI"), &dialog);
    auto* role = new QComboBox(&dialog);
    role->addItem(tr("GI"), QStringLiteral("gi"));
    role->addItem(tr("Lamp"), QStringLiteral("lamp"));
    role->addItem(tr("Flasher"), QStringLiteral("flasher"));
    form->addRow(tr("First LED"), first);
    form->addRow(tr("Last LED"), last);
    form->addRow(tr("GI string number"), number);
    form->addRow(tr("Color"), color);
    form->addRow(tr("Name"), name);
    form->addRow(tr("Role"), role);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    edit::LedRun run;
    run.first = first->value() - 1;
    run.last = last->value() - 1;
    run.number = number->value();
    run.color = toUtf8(ColorEdit::toColor(color->color()).isValid() ? color->color()
                                                                     : QStringLiteral("FFFFFF"));
    run.name = toUtf8(name->text().trimmed().isEmpty() ? QStringLiteral("GI") : name->text().trimmed());
    run.role = toUtf8(role->currentData().toString());
    addLedRun(stringId, run);
}

void MainWindow::showOrderDialog(ComponentKind kind)
{
    if (!m_game) {
        return;
    }
    std::vector<const Component*> items = m_game->ofKind(kind);
    std::stable_sort(items.begin(), items.end(), [](const Component* a, const Component* b) {
        return model::intField(a->fields, "weight") < model::intField(b->fields, "weight");
    });
    QDialog dialog(this);
    dialog.setWindowTitle(kind == ComponentKind::Rule ? tr("Order of the Rules")
                                                      : tr("Order of the Slides"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(tr("Drag them into the order they go in."), &dialog));
    auto* list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("order"));
    list->setDragDropMode(QAbstractItemView::InternalMove);
    for (const Component* component : items) {
        auto* item = new QListWidgetItem(
            fromUtf8(model::textField(component->fields, "title")), list);
        item->setData(kIdRole, fromUtf8(component->id));
    }
    layout->addWidget(list);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(420, 520);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    std::vector<std::string> ids;
    for (int i = 0; i < list->count(); ++i) {
        ids.push_back(toUtf8(list->item(i)->data(kIdRole).toString()));
    }
    orderComponents(ids);
}

void MainWindow::newGameFromManual()
{
    WizardDialog wizard(this);
    if (wizard.exec() != QDialog::Accepted) {
        return;
    }
    if (std::optional<model::Game> game = wizard.takeGame()) {
        setGame(std::move(*game), std::nullopt, true);
        statusBar()->showMessage(tr("The game was created from the device data. Check it, then "
                                    "save it."),
                                 8000);
    }
}

void MainWindow::newProject()
{
    // Which way first: what the project starts as decides its first pages.
    QDialog dialog(this);
    dialog.setWindowTitle(tr("New Project"));
    dialog.setObjectName(QStringLiteral("newProjectDialog"));
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(tr("What do you want to make?"), &dialog));
    std::optional<NewPath> chosen;
    const std::vector<std::tuple<NewPath, QString, QString>> paths = {
        {NewPath::OriginalRom, tr("A machine with its original ROM"),
         tr("Convert a machine to PPUC; PinMAME runs its ROM.")},
        {NewPath::CustomGame, tr("A game of my own in Lua"),
         tr("A custom game: its game flow, rules and media, no ROM.")},
        {NewPath::FromManual, tr("From the machine's manual"),
         tr("The wizard makes the boards, switches and coils from the manual's tables.")},
        {NewPath::Open, tr("Open or import an existing game"),
         tr("A project, a zipped game folder or a config-tool download.")},
    };
    for (const auto& [path, title, description] : paths) {
        auto* button = new QCommandLinkButton(title, description, &dialog);
        connect(button, &QCommandLinkButton::clicked, &dialog, [&dialog, &chosen, path = path] {
            chosen = path;
            dialog.accept();
        });
        layout->addWidget(button);
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() == QDialog::Accepted && chosen) {
        newProjectOf(*chosen);
    }
}

void MainWindow::newProjectOf(NewPath path)
{
    switch (path) {
    case NewPath::FromManual:
        newGameFromManual();
        return;
    case NewPath::Open:
        openProjectFile();
        return;
    case NewPath::OriginalRom:
    case NewPath::CustomGame:
        break;
    }
    const bool custom = path == NewPath::CustomGame;
    model::Game game = runtime::newGame(toUtf8(custom ? tr("New Custom Game") : tr("New Game")));
    if (custom) {
        // ensureVariant makes a custom game's variant of a game whose engine is script.
        model::setFieldAt(game.game().fields, "ini.Game.Engine",
                          value::Value::string("script"));
    }
    const std::string variant = runtime::ensureVariant(game);
    if (custom) {
        if (model::Component* component = game.find(variant)) {
            model::setFieldAt(component->fields, "gameYaml.emGame.enabled",
                              value::Value::boolean(true));
        }
    }
    setGame(std::move(game), std::nullopt, true);
}

void MainWindow::openProjectFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Project"), QString(),
        tr("Projects and games (*.ppuc *.zip *.tar.gz *.tgz *.gz);;PPUC projects (*.ppuc);;"
           "Zipped game folders (*.zip);;config-tool downloads (*.tar.gz *.tgz *.gz);;"
           "All files (*)"));
    if (!path.isEmpty()) {
        openPath(path);
    }
}

void MainWindow::openProjectFolder()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Open Project Folder (the folder with project/manifest.json)"));
    if (path.isEmpty()) {
        return;
    }
    // A game repository (PPUC_Game_Congo) holds its project one folder down (Congo/).
    const std::optional<std::filesystem::path> project = project::projectFolderIn(toPath(path));
    if (!project) {
        QMessageBox::warning(this, tr("Cannot Open"),
                             tr("%1 is no project folder, and holds none. A game folder is "
                                "imported with File -> Import Game Folder.")
                                 .arg(QDir::toNativeSeparators(path)));
        return;
    }
    openPath(fromPath(*project));
}

void MainWindow::importGameFolder()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Import Game Folder (the folder with io-boards.yaml)"));
    if (!path.isEmpty()) {
        openPath(path);
    }
}

void MainWindow::importDownload()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import config-tool Download"), QString(),
        tr("config-tool downloads (*.tar.gz *.tgz *.gz);;All files (*)"));
    if (!path.isEmpty()) {
        openDownload(toPath(path));
    }
}

bool MainWindow::openDownload(const std::filesystem::path& archive)
{
    // Unpacked for as long as the window is open: a game folder's assets are read from there
    // when the project is saved.
    m_unpacked.push_back(archive::newUnpackFolder());
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const archive::Unpacked unpacked = archive::unpack(archive, m_unpacked.back());
    QApplication::restoreOverrideCursor();
    switch (unpacked.holds) {
    case archive::Holds::Nothing:
        showMessages(tr("Cannot Import"), unpacked.messageTexts);
        return false;
    case archive::Holds::Content:
        return importContentFolder(unpacked.folder, unpacked.messageTexts);
    case archive::Holds::GameFolder:
        break;
    }
    project::OpenResult opened = project::openProject(unpacked.folder);
    if (!opened.game) {
        showMessages(tr("Cannot Import"), opened.messageTexts);
        return false;
    }
    setGame(std::move(*opened.game), std::nullopt, true);
    std::vector<text::Message> messages = unpacked.messageTexts;
    messages.insert(messages.end(), opened.messageTexts.begin(), opened.messageTexts.end());
    if (!messages.empty()) {
        showMessages(tr("Imported"), messages);
    }
    return true;
}

void MainWindow::importContent()
{
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Import From config-tool Content (the folder with node/, media/ and file/)"));
    if (!path.isEmpty()) {
        importContentFolder(toPath(path));
    }
}

bool MainWindow::importContentFolder(const std::filesystem::path& folder,
                                     std::vector<text::Message> messages)
{
    const QString path = fromUtf8(io::utf8FromPath(folder));
    if (!dcd::isContentFolder(folder)) {
        QMessageBox::warning(this, tr("Cannot Import"),
                             tr("%1 is not a content export of config-tool: it has no node "
                                "folder with JSON files.")
                                 .arg(path));
        return false;
    }
    text::Message error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const std::vector<dcd::ContentGame> games = dcd::listContentGames(folder, nullptr, &error);
    QApplication::restoreOverrideCursor();
    if (games.empty()) {
        QMessageBox::warning(this, tr("Cannot Import"),
                             error.empty() ? tr("There is no game in %1.").arg(path)
                                           : translated(error));
        return false;
    }
    // A content export can hold games it did not mean to (config-tool's exports leaked entities
    // of earlier ones), so the user picks the one to import.
    std::string chosen = games.front().uuid;
    if (games.size() > 1) {
        QStringList titles;
        for (const dcd::ContentGame& game : games) {
            titles << tr("%1 (%2)").arg(fromUtf8(game.title), fromUtf8(game.uuid));
        }
        bool ok = false;
        const QString title = QInputDialog::getItem(
            this, tr("Import From config-tool Content"),
            tr("The export holds more than one game. Import:"), titles, 0, false, &ok);
        if (!ok) {
            return false;
        }
        chosen = games[static_cast<std::size_t>(titles.indexOf(title))].uuid;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    dcd::ContentImportResult imported = dcd::importContent(folder, chosen);
    QApplication::restoreOverrideCursor();
    messages.insert(messages.end(), imported.messageTexts.begin(), imported.messageTexts.end());
    if (!imported.game) {
        showMessages(tr("Cannot Import"), messages);
        return false;
    }
    setGame(std::move(*imported.game), std::nullopt, true);
    if (!messages.empty()) {
        showMessages(tr("Imported"), messages);
    }
    return true;
}

bool MainWindow::save()
{
    if (!m_game) {
        return false;
    }
    if (!m_path) {
        return saveAs();
    }
    return saveTo(*m_path);
}

bool MainWindow::saveAs()
{
    if (!m_game) {
        return false;
    }
    QString path = QFileDialog::getSaveFileName(this, tr("Save Project"),
                                                fromUtf8(m_game->title()) +
                                                    QLatin1String(project::kProjectExtension),
                                                tr("PPUC projects (*.ppuc)"));
    if (path.isEmpty()) {
        return false;
    }
    if (!project::hasProjectExtension(toPath(path))) {
        path += QLatin1String(project::kProjectExtension);
    }
    return saveToNewPlace(toPath(path));
}

bool MainWindow::saveAsFolder()
{
    if (!m_game) {
        return false;
    }
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Save As Project Folder (an empty folder, or a project folder)"));
    if (path.isEmpty()) {
        return false;
    }
    return saveToNewPlace(toPath(path));
}

bool MainWindow::saveToNewPlace(const std::filesystem::path& path, std::optional<bool> embed)
{
    if (!m_game || m_saving) {
        return false;
    }
    // A new project (or an imported game) saved for the first time.
    const bool first = !m_path.has_value();
    std::error_code code;
    if (m_path && std::filesystem::equivalent(*m_path, path, code)) {
        return saveTo(path);
    }
    // VPX tables the project references outside itself: embedded in the new place, or kept as
    // references.
    if (!embed) {
        QStringList outside;
        for (const project::TableReference& reference : project::tableReferences(*m_game, m_path)) {
            if (!reference.inProject && reference.found) {
                outside << QStringLiteral("<li>%1</li>").arg(fromPath(reference.file).toHtmlEscaped());
            }
        }
        embed = false;
        if (!outside.isEmpty()) {
            QMessageBox box(QMessageBox::Question, tr("Embed VPX Tables?"),
                            tr("The project references VPX tables outside it:<ul>%1</ul>Embed a "
                               "copy of them in the saved project (in its tables folder, which "
                               "git ignores), or keep referencing them where they are?")
                                .arg(outside.join(QString())),
                            QMessageBox::Cancel, this);
            box.setTextFormat(Qt::RichText);
            QPushButton* copies = box.addButton(tr("Embed Copies"), QMessageBox::AcceptRole);
            QPushButton* keep = box.addButton(tr("Keep References"), QMessageBox::RejectRole);
            box.setDefaultButton(copies);
            box.exec();
            if (box.clickedButton() == copies) {
                embed = true;
            } else if (box.clickedButton() != keep) {
                return false;
            }
        }
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const project::TableMove move = project::moveTables(*m_game, m_path, path, *embed);
    QApplication::restoreOverrideCursor();
    if (!move.errors.empty()) {
        QStringList errors;
        for (const text::Message& error : move.errors) {
            errors << translated(error);
        }
        QMessageBox::warning(this, tr("VPX Tables Not Copied"),
                             tr("These VPX tables could not be copied; the project keeps "
                                "referencing them:\n%1").arg(errors.join(QLatin1Char('\n'))));
    }
    bool changed = false;
    if (!move.values.empty()) {
        std::vector<edit::Command> commands;
        for (const project::TableMove::Change& change : move.values) {
            commands.push_back(edit::setField(*m_game, change.id, change.key, Value::string(change.value)));
        }
        applyEdit(edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                                "VPX tables in the new place")),
                                std::move(commands)));
        changed = true;
    }
    if (saveTo(path)) {
        // A new project folder gets AGENTS.md and the skills in its repository; what is there
        // already is kept.
        if (const std::optional<std::filesystem::path> folder = projectFolder(); first && folder) {
            const project::AgentWrite written =
                project::writeProjectAgentFiles(*folder, m_game->title(), false);
            if (written.ok() && !written.written.empty()) {
                statusBar()->showMessage(
                    tr("Saved; AGENTS.md and the skills for coding agents are in %1.")
                        .arg(QDir::toNativeSeparators(fromPath(project::repositoryOf(*folder)))),
                    8000);
            }
        }
        return true;
    }
    if (changed) {
        undo();
    }
    return false;
}

bool MainWindow::saveTo(const std::filesystem::path& path)
{
    // A save runs the event loop at each step (below): not a second save from in there.
    if (!m_game || m_saving) {
        return false;
    }
    // Over a change another program made since it was opened or saved here: only when asked.
    std::error_code code;
    if (m_path && !m_diskStamp.empty() && std::filesystem::equivalent(*m_path, path, code) &&
        changedOnDisk()) {
        switch (askAboutDisk(true)) {
        case DiskAnswer::Overwrite:
            break;
        case DiskAnswer::Reload:
            reloadFromDisk();
            return false;
        case DiskAnswer::Keep:
        case DiskAnswer::Cancel:
            return false;
        }
    }
    project::SaveOptions options;
    options.toolVersion = PPUC_CONFIG_VERSION;
    options.author = toUtf8(authorName());
    // The save runs here, on the window's thread, which alone touches the game; at each step the
    // bar moves and the events are handled, so the window is drawn and does not hang. The dialog
    // is modal, so nothing else is edited meanwhile, and it appears only for a save that takes
    // a while. The watcher is quiet: what changes on disk now is this save's own writing.
    QProgressDialog progress(this);
    progress.setObjectName(QStringLiteral("saveProgress"));
    progress.setWindowTitle(tr("Saving"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setCancelButton(nullptr);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.setMinimumDuration(400);
    progress.setMinimumWidth(420);
    options.progress = [this, &progress](const project::SaveProgress& step) {
        progress.setMaximum(std::max(step.total, 1));
        if (!step.step.empty()) {
            progress.setLabelText(translated(step.step));
        }
        progress.setValue(step.done);
        if (m_saveStepHook) {
            m_saveStepHook();
        }
    };
    m_saving = true;
    const QSignalBlocker quiet(m_diskWatcher);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const project::SaveResult saved = project::saveProject(*m_game, path, options);
    QApplication::restoreOverrideCursor();
    progress.close();
    m_saving = false;
    if (!saved.ok) {
        QMessageBox::critical(this, tr("Cannot Save"), translated(saved.errorText, saved.error));
        return false;
    }
    m_path = path;
    m_diskStamp = project::diskStamp(path);
    m_ignoredStamp.clear();
    watchDisk();
    // The watcher saw this save's own writes.
    m_diskTimer->stop();
    m_history.markSaved();
    updateTitle();
    saveSession();
    statusBar()->showMessage(tr("Saved; %n component(s) changed.", nullptr, saved.stamped), 5000);
    return true;
}

void MainWindow::showWiring()
{
    if (!m_game) {
        return;
    }
    auto* dialog = new QDialog(this);
    dialog->setObjectName(QStringLiteral("wiringDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Wiring of %1").arg(fromUtf8(m_game->title())));
    auto* layout = new QVBoxLayout(dialog);
    auto* view = new QTextBrowser(dialog);
    view->setObjectName(QStringLiteral("wiring"));
    view->setMarkdown(fromUtf8(runtime::wiringDocument(*m_game)));
    layout->addWidget(view, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    QPushButton* save = buttons->addButton(tr("Save As..."), QDialogButtonBox::ActionRole);
    connect(save, &QPushButton::clicked, dialog, [this, dialog] {
        const QString path = QFileDialog::getSaveFileName(
            dialog, tr("Save Wiring"), QString::fromLatin1(runtime::kWiringFile),
            tr("Markdown (*.md)"));
        if (!path.isEmpty()) {
            saveWiring(toPath(path));
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    layout->addWidget(buttons);
    dialog->resize(900, 700);
    dialog->show();
}

void MainWindow::showWiringDiagram()
{
    if (!m_game) {
        return;
    }
    if (!m_wiringDiagram) {
        m_wiringDiagram = new WiringDiagramWindow(
            [this]() -> const model::Game* { return m_game ? &*m_game : nullptr; }, this);
        m_wiringDiagram->setEditHandler([this](edit::Command command) { applyEdit(std::move(command)); });
        connect(m_wiringDiagram, &WiringDiagramWindow::openRequested, this,
                [this](const std::string& id) {
                    selectComponent(id);
                    raise();
                    activateWindow();
                });
    }
    m_wiringDiagram->show();
    m_wiringDiagram->raise();
    m_wiringDiagram->activateWindow();
}

void MainWindow::showVirtualMachine()
{
    if (!m_game) {
        return;
    }
    if (!m_virtualMachine) {
        m_virtualMachine = new VirtualMachineWindow(
            [this]() -> const model::Game* { return m_game ? &*m_game : nullptr; },
            [this](const std::string& variantId, QString* error) -> std::optional<QString> {
                if (!m_game) {
                    return std::nullopt;
                }
                const std::filesystem::path folder = runFolder(variantId);
                const project::ExportResult exported =
                    project::exportVariant(*m_game, variantId, folder, m_path);
                if (!exported.ok) {
                    *error = translated(exported.errorText, exported.error);
                    return std::nullopt;
                }
                return fromUtf8(io::utf8FromPath(folder));
            },
            this);
        connect(m_virtualMachine, &VirtualMachineWindow::openRequested, this,
                [this](const std::string& id) {
                    selectComponent(id);
                    raise();
                    activateWindow();
                });
        connect(m_virtualMachine, &VirtualMachineWindow::issuesChanged, this,
                [this] { refreshIssues(false); });
    } else {
        m_virtualMachine->refresh();
    }
    m_virtualMachine->show();
    m_virtualMachine->raise();
    m_virtualMachine->activateWindow();
}

void MainWindow::showRulesPlayfield()
{
    if (!m_game) {
        return;
    }
    if (!m_rulesPlayfield) {
        m_rulesPlayfield = new RulesPlayfieldWindow(
            [this]() -> const model::Game* { return m_game ? &*m_game : nullptr; }, this);
        connect(m_rulesPlayfield, &RulesPlayfieldWindow::openRequested, this,
                [this](const std::string& id, int line) {
                    selectComponent(id);
                    m_editor->showLuaLine(line);
                    raise();
                    activateWindow();
                });
    }
    m_rulesPlayfield->refresh();
    m_rulesPlayfield->show();
    m_rulesPlayfield->raise();
    m_rulesPlayfield->activateWindow();
}

void MainWindow::showCollaboration()
{
    if (!m_game) {
        return;
    }
    if (!m_collaboration) {
        m_collaboration = new CollaborationWindow(
            [this] {
                return CollaborationWindow::Project{m_game ? &*m_game : nullptr, projectFolder()};
            },
            [this](const std::string& id, bool withoutPacks) {
                return makeTablePackage(id, withoutPacks);
            },
            this);
        connect(m_collaboration, &CollaborationWindow::saveAsFolderRequested, this, [this] {
            saveAsFolder();
            m_collaboration->refresh();
        });
        connect(m_collaboration, &CollaborationWindow::handbookRequested, this,
                [this] { showHandbook(QStringLiteral("16-collaboration.md")); });
    }
    m_collaboration->refresh();
    m_collaboration->show();
    m_collaboration->raise();
    m_collaboration->activateWindow();
}

void MainWindow::showBoards()
{
    if (!m_boards) {
        m_boards = new BoardsWindow(
            [this]() -> const model::Game* { return m_game ? &*m_game : nullptr; },
            [this](QString* error) -> std::optional<QString> {
                if (!m_game) {
                    return std::nullopt;
                }
                const Component* variant = runtime::defaultVariant(*m_game);
                const std::string variantId = variant ? variant->id : std::string();
                const std::filesystem::path folder = runFolder(variantId);
                const project::ExportResult exported =
                    project::exportVariant(*m_game, variantId, folder, m_path);
                if (!exported.ok) {
                    *error = translated(exported.errorText, exported.error);
                    return std::nullopt;
                }
                return fromUtf8(io::utf8FromPath(folder));
            },
            this);
        connect(m_boards, &BoardsWindow::openRequested, this, [this](const std::string& id) {
            selectComponent(id);
            raise();
            activateWindow();
        });
        connect(m_boards, &BoardsWindow::issuesChanged, this, [this] {
            if (m_game) {
                refreshIssues(false);
            }
        });
    } else {
        m_boards->refresh();
    }
    m_boards->show();
    m_boards->raise();
    m_boards->activateWindow();
}

bool MainWindow::saveWiring(const std::filesystem::path& path)
{
    if (!m_game) {
        return false;
    }
    std::string error;
    if (!io::writeTextFile(path, runtime::wiringDocument(*m_game), &error)) {
        showMessages(tr("Cannot Save"), {text::literal(error)});
        return false;
    }
    statusBar()->showMessage(tr("Saved %1").arg(fromUtf8(io::utf8FromPath(path))), 5000);
    return true;
}

void MainWindow::addVariantFrom()
{
    if (!m_game) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Add Variant From"), QString(),
        tr("Projects and games (*.ppuc *.zip *.tar.gz *.tgz *.gz);;All files (*)"));
    if (!path.isEmpty()) {
        addVariantFromPath(path);
    }
}

bool MainWindow::addVariantFromPath(const QString& path)
{
    if (!m_game) {
        return false;
    }
    m_loadingVariant = true;
    m_loadedVariant.reset();
    const bool loaded = openPath(path);
    m_loadingVariant = false;
    if (!loaded || !m_loadedVariant) {
        return false;
    }
    edit::VariantImport imported = edit::importAsVariant(*m_game, *m_loadedVariant);
    m_loadedVariant.reset();
    if (imported.variantId.empty()) {
        QMessageBox::information(this, tr("Add Variant"), tr("The game has no enabled variant."));
        return false;
    }
    applyEdit(std::move(imported.command));
    selectComponent(imported.variantId);
    // Where the machines differ: the project's stays as it is.
    std::vector<text::Message> report;
    if (imported.differences.empty()) {
        report.push_back(text::message(QT_TRANSLATE_NOOP(
            "ppucconfig::core", "the import's wiring is the same as the project's")));
    } else {
        report.push_back(text::message(QT_TRANSLATE_NOOP(
            "ppucconfig::core",
            "the import's machine differs from the project's; the project's stays as it is:")));
        report.insert(report.end(), imported.differences.begin(), imported.differences.end());
    }
    report.insert(report.end(), imported.notes.begin(), imported.notes.end());
    showMessages(tr("Added as a Variant"), report);
    return true;
}

std::filesystem::path MainWindow::runFolder(const std::string& variantId) const
{
    const Component* variant = m_game ? m_game->find(variantId) : nullptr;
    const std::string name = variant ? project::variantFolderName(*m_game, *variant) : "game";
    return toPath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) / "run" /
           io::pathFromUtf8(m_game ? m_game->projectId() : std::string("project")) /
           io::pathFromUtf8(name);
}

void MainWindow::playWithPpuc()
{
    if (!m_game) {
        return;
    }
    RunSettings settings = loadRunSettings();
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Play With ppuc-pinmame"));
    dialog.setObjectName(QStringLiteral("playPpucDialog"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    // ppuc-pinmame is not part of the tool: the one built or installed, where it is. Chosen here
    // it is kept, as in Settings under Run.
    auto* program = new QLineEdit(findPpucPinmame(settings), &dialog);
    program->setObjectName(QStringLiteral("ppucPinmame"));
    program->setPlaceholderText(tr("Not found: choose ppuc-pinmame"));
    program->setToolTip(tr("ppuc-pinmame's executable, built or installed: kept for the next "
                           "run, as in Settings under Run."));
    auto* chooseProgram = new QPushButton(tr("Choose..."), &dialog);
    connect(chooseProgram, &QPushButton::clicked, &dialog, [&dialog, program] {
        const QString path = QFileDialog::getOpenFileName(&dialog, tr("Choose ppuc-pinmame"),
                                                          QFileInfo(program->text()).path());
        if (!path.isEmpty()) {
            program->setText(path);
        }
    });
    auto* programRow = new QHBoxLayout;
    programRow->addWidget(program, 1);
    programRow->addWidget(chooseProgram);
    form->addRow(tr("ppuc-pinmame"), programRow);
    auto* variant = new QComboBox(&dialog);
    for (const Component* candidate : runtime::variants(*m_game)) {
        variant->addItem(ComponentEditor::componentLabel(*candidate), fromUtf8(candidate->id));
    }
    if (const Component* current = m_game->find(currentId());
        current && current->kind == ComponentKind::Variant) {
        variant->setCurrentIndex(std::max(0, variant->findData(fromUtf8(current->id))));
    }
    form->addRow(tr("Variant"), variant);
    layout->addLayout(form);
    auto* boards = new QRadioButton(tr("On the boards, through a USB-RS485 adapter:"), &dialog);
    auto* port = new QComboBox(&dialog);
    port->setEditable(true);
    port->addItems(serialPorts());
    const QString lastPort = QSettings().value(QStringLiteral("run/serialPort")).toString();
    if (!lastPort.isEmpty()) {
        if (port->findText(lastPort) < 0) {
            port->addItem(lastPort);
        }
        port->setCurrentText(lastPort);
    }
    port->setToolTip(tr("The adapter's serial port; empty: the one the game's ppuc.ini names."));
    auto* bench = new QRadioButton(tr("On the desk: no boards, a ball model answers the coils "
                                      "(a custom game)"),
                                   &dialog);
    auto* none = new QRadioButton(tr("No boards at all"), &dialog);
    boards->setChecked(true);
    auto* portRow = new QHBoxLayout;
    portRow->addSpacing(24);
    portRow->addWidget(port, 1);
    layout->addWidget(boards);
    layout->addLayout(portRow);
    layout->addWidget(bench);
    layout->addWidget(none);
    connect(boards, &QRadioButton::toggled, port, &QWidget::setEnabled);

    // Diagnostics for this run only: ppuc-pinmame's options, never saved in the project
    // (model/IniTiers.h). Nothing is chosen when the dialog opens.
    auto* diagnostics = new QGroupBox(tr("For this run only"), &dialog);
    diagnostics->setObjectName(QStringLiteral("oneRunOptions"));
    auto* diagnosticsLayout = new QGridLayout(diagnostics);
    const std::vector<std::pair<QString, QString>> flags = {
        {QStringLiteral("--debug-switches"), tr("Log switches")},
        {QStringLiteral("--debug-coils"), tr("Log coils")},
        {QStringLiteral("--debug-lamps"), tr("Log lamps")},
        {QStringLiteral("--debug-effects"), tr("Log effects")},
        {QStringLiteral("--debug-sound-commands"), tr("Log sound commands")},
        {QStringLiteral("--debug-errors"), tr("Log bus errors")},
        {QStringLiteral("--debug"), tr("Log everything")},
        {QStringLiteral("--switch-monitor"), tr("Switch monitor on the backbox")},
        {QStringLiteral("--no-sound"), tr("No sound")},
    };
    std::vector<QCheckBox*> flagBoxes;
    for (std::size_t i = 0; i < flags.size(); ++i) {
        auto* box = new QCheckBox(flags[i].second, diagnostics);
        box->setObjectName(flags[i].first);
        box->setToolTip(flags[i].first);
        diagnosticsLayout->addWidget(box, static_cast<int>(i / 2), static_cast<int>(i % 2));
        flagBoxes.push_back(box);
    }
    auto* benchTest = new QComboBox(diagnostics);
    benchTest->setObjectName(QStringLiteral("benchTest"));
    benchTest->addItem(tr("No bench test: play the game"), QString());
    benchTest->addItem(tr("Switch test"), QStringLiteral("--switch-test"));
    benchTest->addItem(tr("Coil test"), QStringLiteral("--coil-test"));
    benchTest->addItem(tr("Lamp test"), QStringLiteral("--lamp-test"));
    benchTest->addItem(tr("GI test"), QStringLiteral("--gi-test"));
    benchTest->addItem(tr("Flasher test"), QStringLiteral("--flasher-test"));
    benchTest->addItem(tr("LED string test"), QStringLiteral("--led-string-test"));
    auto* interactive = new QCheckBox(tr("Choose each one"), diagnostics);
    interactive->setToolTip(QStringLiteral("--interactive"));
    interactive->setEnabled(false);
    connect(benchTest, &QComboBox::currentIndexChanged, interactive,
            [benchTest, interactive](int) {
                interactive->setEnabled(!benchTest->currentData().toString().isEmpty());
            });
    const int benchRow = static_cast<int>((flags.size() + 1) / 2);
    diagnosticsLayout->addWidget(benchTest, benchRow, 0);
    diagnosticsLayout->addWidget(interactive, benchRow, 1);
    layout->addWidget(diagnostics);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Play"));
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    // Play only with a program that runs.
    const auto checkProgram = [program, buttons] {
        const bool runs = isRunnable(program->text().trimmed());
        buttons->button(QDialogButtonBox::Ok)->setEnabled(runs);
        program->setStyleSheet(runs || program->text().trimmed().isEmpty()
                                   ? QString()
                                   : QStringLiteral("color: #b02020"));
    };
    connect(program, &QLineEdit::textChanged, &dialog, checkProgram);
    checkProgram();
    if (variant->count() == 0 || dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QString chosen = program->text().trimmed();
    if (chosen != findPpucPinmame(settings)) {
        settings.ppucPinmame = chosen;
        saveRunSettings(settings);
    }

    // One program on the port: the Boards window lets go of it.
    if (boards->isChecked() && m_boards && m_boards->isConnected()) {
        m_boards->disconnectBus();
    }
    const std::string id = toUtf8(variant->currentData().toString());
    const std::filesystem::path folder = runFolder(id);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const project::ExportResult exported = project::exportVariant(*m_game, id, folder, m_path);
    QApplication::restoreOverrideCursor();
    if (!exported.ok) {
        QMessageBox::critical(this, tr("Cannot Play"), translated(exported.errorText, exported.error));
        return;
    }
    const Connection connection = boards->isChecked() ? Connection::Boards
                                  : bench->isChecked() ? Connection::Bench
                                                       : Connection::None;
    if (connection == Connection::Boards) {
        QSettings().setValue(QStringLiteral("run/serialPort"), port->currentText().trimmed());
    }
    auto* window = new RunWindow(tr("ppuc-pinmame: %1").arg(variant->currentText()), this);
    window->show();
    QStringList oneRun;
    for (const QCheckBox* box : flagBoxes) {
        if (box->isChecked()) {
            oneRun << box->objectName();
        }
    }
    if (const QString test = benchTest->currentData().toString(); !test.isEmpty()) {
        oneRun << test;
        if (interactive->isChecked()) {
            oneRun << QStringLiteral("--interactive");
        }
    }
    window->start(appExecutable(chosen), ppucArguments(fromUtf8(io::utf8FromPath(folder)), connection,
                                         port->currentText().trimmed(), oneRun));
}

// PPUC's plugin into VPX's settings folder (vpx/PluginInstall.h): the one in the settings
// (-PrefPath), or VPX's usual one. Needs no project.
void MainWindow::installVpxPlugin()
{
    const QString title = tr("Install PPUC Plugin Into Visual Pinball X");
    if (vpx::vpxIsRunning()) {
        QMessageBox::information(this, title,
                                 tr("Visual Pinball X is running. Quit it first: it writes its "
                                    "settings when it quits, over the plugin's."));
        return;
    }
    std::filesystem::path settings = toPath(loadRunSettings().vpxPrefs);
    if (settings.empty()) {
        const std::filesystem::path base = vpx::settingsBase();
        const std::optional<std::filesystem::path> newest = vpx::newestSettingsFolder(base);
        if (!newest) {
            QMessageBox::information(
                this, title,
                tr("Visual Pinball X has no settings folder in %1 yet. Start it once, quit it, "
                   "and install the plugin then.")
                    .arg(QDir::toNativeSeparators(fromPath(base))));
            return;
        }
        settings = *newest;
        if (vpx::settingsVersion(settings) < vpx::kMinimumVpx) {
            QMessageBox::information(
                this, title,
                tr("PPUC's plugin needs Visual Pinball X %1.%2 or newer, and the newest one "
                   "that has run here is %3. Install a newer Visual Pinball X, start it once, "
                   "quit it, and install the plugin then.")
                    .arg(vpx::kMinimumVpx.first)
                    .arg(vpx::kMinimumVpx.second)
                    .arg(fromPath(settings.filename())));
            return;
        }
    }
    const QString source = QFileDialog::getOpenFileName(
        this, tr("Choose PPUC's Plugin"), QString(),
        tr("PPUC's plugin (*.zip plugin.cfg);;All files (*)"));
    if (source.isEmpty()) {
        return;
    }
    const vpx::InstallResult result = vpx::installPlugin(toPath(source), settings);
    if (!result.ok) {
        QMessageBox::warning(this, title,
                             tr("The plugin was not installed: %1").arg(fromUtf8(result.error)));
        return;
    }
    QString text = tr("PPUC's plugin is in %1, and the PPUC, PUP and AltSound plugins are "
                      "switched on in %2.")
                       .arg(QDir::toNativeSeparators(fromPath(result.pluginFolder)),
                            QDir::toNativeSeparators(fromPath(result.ini)));
    if (!result.backup.empty()) {
        text += QStringLiteral("\n\n") +
                tr("The previous settings are kept as %1.")
                    .arg(QDir::toNativeSeparators(fromPath(result.backup)));
    }
    QMessageBox::information(this, title, text);
}

void MainWindow::playInVpx()
{
    if (!m_game) {
        return;
    }
    RunSettings settings = loadRunSettings();
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Play In Visual Pinball X"));
    dialog.setObjectName(QStringLiteral("playVpxDialog"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto* variant = new QComboBox(&dialog);
    for (const Component* candidate : runtime::variants(*m_game)) {
        if (runtime::variantEngine(*candidate) == "script") {
            variant->addItem(ComponentEditor::componentLabel(*candidate), fromUtf8(candidate->id));
        }
    }
    if (variant->count() == 0) {
        QMessageBox::information(this, tr("Play In Visual Pinball X"),
                                 tr("Only a custom game (a variant with the engine script) plays "
                                    "in Visual Pinball X; the project has none."));
        return;
    }
    if (const Component* current = m_game->find(currentId());
        current && current->kind == ComponentKind::Variant) {
        variant->setCurrentIndex(std::max(0, variant->findData(fromUtf8(current->id))));
    }
    // Visual Pinball X is not part of the tool: the one installed or built, where it is. Chosen
    // here it is kept, as in Settings under Run.
    auto* program = new QLineEdit(findVpx(settings), &dialog);
    program->setObjectName(QStringLiteral("vpx"));
    program->setPlaceholderText(tr("Not found: choose Visual Pinball X"));
    program->setToolTip(tr("Visual Pinball X (on macOS its .app), installed or built: kept for "
                           "the next run, as in Settings under Run. Its PPUC plugin must be "
                           "enabled."));
    auto* chooseProgram = new QPushButton(tr("Choose..."), &dialog);
    connect(chooseProgram, &QPushButton::clicked, &dialog, [&dialog, program] {
        const QString start = program->text().isEmpty()
                                  ? QStringLiteral("/Applications")
                                  : QFileInfo(program->text()).path();
        const QString path =
            QFileDialog::getOpenFileName(&dialog, tr("Choose Visual Pinball X"), start);
        if (!path.isEmpty()) {
            program->setText(path);
        }
    });
    auto* programRow = new QHBoxLayout;
    programRow->addWidget(program, 1);
    programRow->addWidget(chooseProgram);
    form->addRow(tr("Visual Pinball X"), programRow);
    form->addRow(tr("Custom game"), variant);
    // The table: the one in the variant's table folder, else the one remembered for it.
    auto tableKey = [](const QString& id) { return QStringLiteral("run/vpxTable/") + id; };
    auto ownTable = [this](const QString& id) -> QString {
        const std::filesystem::path folder = tableFolderOf(toUtf8(id));
        const std::vector<std::filesystem::path> tables =
            folder.empty() ? std::vector<std::filesystem::path>() : project::tablesIn(folder);
        return tables.empty() ? QString() : fromPath(tables.front());
    };
    auto tableOf = [tableKey, ownTable](const QString& id) {
        const QString own = ownTable(id);
        return own.isEmpty() ? QSettings().value(tableKey(id)).toString() : own;
    };
    auto* table = new QLineEdit(&dialog);
    table->setText(tableOf(variant->currentData().toString()));
    connect(variant, &QComboBox::currentIndexChanged, table, [table, variant, tableOf](int) {
        table->setText(tableOf(variant->currentData().toString()));
    });
    auto* browse = new QPushButton(tr("Choose..."), &dialog);
    connect(browse, &QPushButton::clicked, &dialog, [&dialog, table] {
        const QString path = QFileDialog::getOpenFileName(
            &dialog, tr("Choose the Visual Pinball X Table"), table->text(),
            tr("Visual Pinball X tables (*.vpx);;All files (*)"));
        if (!path.isEmpty()) {
            table->setText(path);
        }
    });
    auto* tableRow = new QHBoxLayout;
    tableRow->addWidget(table, 1);
    tableRow->addWidget(browse);
    form->addRow(tr("Table"), tableRow);
    layout->addLayout(form);
    auto* note = new QLabel(tr("A table in the variant's table folder plays with everything in "
                               "it: the game is written there with its packs. Any other table gets "
                               "the game in ppuc/ beside it. Either plays it in place of its ROM "
                               "(<table>.ppuc.yaml); VPX's PPUC plugin must be enabled."),
                            &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Play"));
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    // Play only with a program that runs and a table.
    const auto checkReady = [program, table, buttons] {
        const bool runs = isRunnable(program->text().trimmed());
        buttons->button(QDialogButtonBox::Ok)
            ->setEnabled(runs && !table->text().trimmed().isEmpty());
        program->setStyleSheet(runs || program->text().trimmed().isEmpty()
                                   ? QString()
                                   : QStringLiteral("color: #b02020"));
    };
    connect(program, &QLineEdit::textChanged, &dialog, checkReady);
    connect(table, &QLineEdit::textChanged, &dialog, checkReady);
    checkReady();
    dialog.resize(560, dialog.sizeHint().height());
    if (dialog.exec() != QDialog::Accepted || table->text().trimmed().isEmpty()) {
        return;
    }
    const QString chosen = program->text().trimmed();
    if (chosen != findVpx(settings)) {
        settings.vpx = chosen;
        saveRunSettings(settings);
    }
    const QString tablePath = table->text().trimmed();
    const QString id = variant->currentData().toString();
    const std::filesystem::path own = tableFolderOf(toUtf8(id));
    std::error_code code;
    const bool inOwn =
        !own.empty() && std::filesystem::equivalent(toPath(tablePath).parent_path(), own, code);
    if (!inOwn) {
        QSettings().setValue(tableKey(id), tablePath);
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const project::ExportResult exported =
        inOwn ? project::writeTable(*m_game, toUtf8(id), own, nullptr, m_path)
              : project::exportForVpx(*m_game, toUtf8(id), toPath(tablePath));
    QApplication::restoreOverrideCursor();
    if (!exported.ok) {
        QMessageBox::critical(this, tr("Cannot Play"), translated(exported.errorText, exported.error));
        return;
    }
    auto* window = new RunWindow(tr("Visual Pinball X: %1").arg(variant->currentText()), this);
    window->show();
    window->start(appExecutable(chosen), vpxArguments(tablePath, settings.vpxPrefs));
}

void MainWindow::exportToStick()
{
    if (!m_game) {
        return;
    }
    RunSettings settings = loadRunSettings();
    QString start = settings.lastStick;
    if (start.isEmpty() || !QFileInfo(start).isDir()) {
#ifdef Q_OS_MACOS
        start = QStringLiteral("/Volumes");
#else
        start = QStringLiteral("/media");
#endif
    }
    const QString stick = QFileDialog::getExistingDirectory(
        this, tr("Choose the USB Stick (its top folder)"), start);
    if (stick.isEmpty()) {
        return;
    }
    settings.lastStick = stick;
    saveRunSettings(settings);
    const QString folder = settings.stickGamesFolder.isEmpty() ? QStringLiteral("ppuc")
                                                               : settings.stickGamesFolder;
    const std::filesystem::path target = toPath(stick) / toPath(folder);
    const model::Game& game = *m_game;
    std::vector<std::string> names;
    // With PUP windows on the machine's monitors, the PUP packs are converted for them.
    const std::optional<runtime::PupLayout> pup = runtime::machinePupLayout(game);
    project::ExportResult exported;
    runExport(
        [&] {
            exported = project::exportStartMenu(game, target, &names, m_path,
                                                pup ? &*pup : nullptr);
            return exported;
        },
        target);
    if (exported.ok && pup && !exported.pupPacks.empty()) {
        convertExportedPupPacks(exported.pupPacks, *pup);
    }
}

void MainWindow::convertExportedPupPacks(const std::vector<project::PupPackExport>& packs,
                                         const runtime::PupLayout& layout)
{
    text::Message error;
    const runtime::PupMediaTools tools =
        runtime::ffmpegPupTools(toPath(findFfmpeg(loadRunSettings())), {}, &error,
                                layout.codec);
    QProgressDialog progress(tr("Converting the PUP packs for the machine's monitors..."),
                             tr("Cancel"), 0, 0, this);
    progress.setWindowTitle(tr("PUP Packs"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    std::atomic<bool> cancel{false};
    connect(&progress, &QProgressDialog::canceled, this, [&cancel] { cancel = true; });

    std::vector<text::Message> messages;
    if (!tools.encode) {
        messages.push_back(error);
    }
    std::vector<runtime::PupConvertReport> reports(packs.size());
    QEventLoop loop;
    QThread* thread = QThread::create([&] {
        for (std::size_t i = 0; i < packs.size() && !cancel; ++i) {
            const QString name = fromUtf8(io::utf8FromPath(packs[i].target.filename()));
            reports[i] = runtime::convertPupPackAssets(
                packs[i].assets, packs[i].folder, packs[i].target, layout, tools,
                [&progress, name](const runtime::PupConvertProgress& state) {
                    const QString file = fromUtf8(state.file);
                    const int done = static_cast<int>(state.done);
                    const int total = static_cast<int>(state.total);
                    QMetaObject::invokeMethod(
                        &progress,
                        [&progress, name, file, done, total] {
                            progress.setMaximum(std::max(1, total));
                            progress.setValue(std::min(done, std::max(1, total) - 1));
                            progress.setLabelText(name + QStringLiteral(": ") + file);
                        },
                        Qt::QueuedConnection);
                },
                &cancel);
        }
    });
    connect(thread, &QThread::finished, &loop, &QEventLoop::quit);
    thread->start();
    loop.exec();
    thread->wait();
    delete thread;
    progress.reset();

    for (std::size_t i = 0; i < packs.size(); ++i) {
        const runtime::PupConvertReport& report = reports[i];
        const std::string name = io::utf8FromPath(packs[i].target.filename());
        for (const text::Message& note : report.notes) {
            messages.push_back(note);
        }
        messages.push_back(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core",
                              "PUP pack %1: %2 converted, %3 copied, %4 unchanged, %5 left out"),
            name, report.converted, report.copied, report.unchanged, report.leftOut.size()));
        for (const std::string& file : report.alpha) {
            messages.push_back(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "PUP pack %1: %2 kept with its transparency, decoded in "
                                  "software on the Pi"),
                name, file));
        }
        for (const auto& [file, message] : report.failed) {
            messages.push_back(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "PUP pack %1: %2 failed: %3"),
                name, file, message));
        }
    }
    if (cancel) {
        messages.push_back(text::message(QT_TRANSLATE_NOOP(
            "ppucconfig::core",
            "Cancelled. Exporting to the stick again goes on where it stopped.")));
    }
    showMessages(tr("PUP Packs"), messages);
}

void MainWindow::showExportDialog()
{
    if (!m_game) {
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Export"));
    dialog.setObjectName(QStringLiteral("exportDialog"));
    auto* layout = new QVBoxLayout(&dialog);

    // What goes where.
    auto* one = new QRadioButton(tr("One variant for the machine"), &dialog);
    auto* variant = new QComboBox(&dialog);
    auto* zip = new QCheckBox(tr("As a zip"), &dialog);
    auto* all = new QRadioButton(tr("All variants with the start menu (a games folder for ppuc-menu)"),
                                 &dialog);
    auto* vpx = new QRadioButton(tr("A custom game for Visual Pinball X, beside its table"), &dialog);
    auto* custom = new QComboBox(&dialog);
    auto* package = new QRadioButton(tr("A table package: the variant's table folder with its "
                                        "table, packs and game, as a zip to pass on"),
                                     &dialog);
    auto* packaged = new QComboBox(&dialog);
    auto* small = new QCheckBox(tr("Without packs"), &dialog);
    small->setToolTip(tr("Leaves out the PUP and AltSound packs: a small package, for someone who "
                         "works on the rules."));
    for (const Component* candidate : runtime::variants(*m_game)) {
        variant->addItem(ComponentEditor::componentLabel(*candidate), fromUtf8(candidate->id));
        packaged->addItem(ComponentEditor::componentLabel(*candidate), fromUtf8(candidate->id));
        if (runtime::variantEngine(*candidate) == "script") {
            custom->addItem(ComponentEditor::componentLabel(*candidate), fromUtf8(candidate->id));
        }
    }
    if (const Component* current = m_game->find(currentId());
        current && current->kind == ComponentKind::Variant) {
        variant->setCurrentIndex(std::max(0, variant->findData(fromUtf8(current->id))));
        custom->setCurrentIndex(std::max(0, custom->findData(fromUtf8(current->id))));
        packaged->setCurrentIndex(std::max(0, packaged->findData(fromUtf8(current->id))));
    }
    package->setEnabled(m_path.has_value());
    if (!m_path) {
        package->setToolTip(tr("Save the project first: the table folders are beside it."));
    }
    one->setChecked(true);
    vpx->setEnabled(custom->count() > 0);
    if (custom->count() == 0) {
        vpx->setToolTip(tr("The project has no custom game (a variant with the engine script)."));
    }
    auto* oneRow = new QHBoxLayout;
    oneRow->addSpacing(24);
    oneRow->addWidget(variant, 1);
    oneRow->addWidget(zip);
    auto* vpxRow = new QHBoxLayout;
    vpxRow->addSpacing(24);
    vpxRow->addWidget(custom, 1);
    layout->addWidget(one);
    layout->addLayout(oneRow);
    layout->addWidget(all);
    layout->addWidget(vpx);
    layout->addLayout(vpxRow);
    auto* packageRow = new QHBoxLayout;
    packageRow->addSpacing(24);
    packageRow->addWidget(packaged, 1);
    packageRow->addWidget(small);
    layout->addWidget(package);
    layout->addLayout(packageRow);
    auto update = [&] {
        variant->setEnabled(one->isChecked());
        zip->setEnabled(one->isChecked());
        custom->setEnabled(vpx->isChecked());
        packaged->setEnabled(package->isChecked());
        small->setEnabled(package->isChecked());
    };
    for (QRadioButton* button : {one, all, vpx, package}) {
        connect(button, &QRadioButton::toggled, &dialog, update);
    }
    update();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const model::Game& game = *m_game;
    if (one->isChecked()) {
        const std::string id = toUtf8(variant->currentData().toString());
        const Component* chosen = game.find(id);
        if (!chosen) {
            return;
        }
        QString path;
        if (zip->isChecked()) {
            path = QFileDialog::getSaveFileName(
                this, tr("Export As Zip"),
                fromUtf8(project::variantFolderName(game, *chosen)) + QLatin1String(".zip"),
                tr("Zip archives (*.zip)"));
            if (!path.isEmpty() && !path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) {
                path += QLatin1String(".zip");
            }
        } else {
            path = QFileDialog::getExistingDirectory(
                this, tr("Export To Folder (for example the 'ppuc' folder of a USB stick)"));
        }
        if (!path.isEmpty()) {
            const std::filesystem::path target = toPath(path);
            runExport([&] { return project::exportVariant(game, id, target, m_path); }, target);
        }
    } else if (package->isChecked()) {
        makeTablePackage(toUtf8(packaged->currentData().toString()), small->isChecked());
    } else if (all->isChecked()) {
        const QString path = QFileDialog::getExistingDirectory(
            this, tr("Export To Games Folder (the folder ppuc-menu lists)"));
        if (!path.isEmpty()) {
            const std::filesystem::path target = toPath(path);
            runExport([&] { return project::exportStartMenu(game, target, nullptr, m_path); }, target);
        }
    } else {
        const std::string id = toUtf8(custom->currentData().toString());
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Choose the Visual Pinball X Table"), QString(),
            tr("Visual Pinball X tables (*.vpx);;All files (*)"));
        if (!path.isEmpty()) {
            const std::filesystem::path table = toPath(path);
            runExport([&] { return project::exportForVpx(game, id, table); },
                      table.parent_path());
        }
    }
}

std::optional<std::filesystem::path> MainWindow::makeTablePackage(const std::string& variantId,
                                                                  bool withoutPacks)
{
    const std::filesystem::path folder = tableFolderOf(variantId);
    if (folder.empty()) {
        return std::nullopt;
    }
    QString path = QFileDialog::getSaveFileName(
        this, tr("Export Table Package"), fromPath(folder.filename()) + QLatin1String(".zip"),
        tr("Zip archives (*.zip)"));
    if (path.isEmpty()) {
        return std::nullopt;
    }
    if (!path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) {
        path += QLatin1String(".zip");
    }
    const std::filesystem::path target = toPath(path);
    const project::TablePacks packs =
        withoutPacks ? project::TablePacks::LeftOut : project::TablePacks::Included;
    const bool done = runExport(
        [&] {
            return project::exportTablePackage(*m_game, variantId, folder, target, m_path, packs);
        },
        target);
    return done ? std::optional<std::filesystem::path>(target) : std::nullopt;
}

bool MainWindow::runExport(const std::function<project::ExportResult()>& exporter,
                           const std::filesystem::path& target)
{
    int errors = 0;
    for (const validate::Issue& issue : m_issues) {
        errors += issue.severity == validate::Severity::Error ? 1 : 0;
    }
    if (errors > 0 &&
        QMessageBox::warning(this, tr("Export"),
                             tr("The game has %n error(s) (see Issues). A machine may refuse it, "
                                "or a coil may burn. Export anyway?",
                                nullptr, errors),
                             QMessageBox::Yes | QMessageBox::Cancel,
                             QMessageBox::Cancel) != QMessageBox::Yes) {
        return false;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const project::ExportResult exported = exporter();
    QApplication::restoreOverrideCursor();
    if (!exported.ok) {
        QMessageBox::critical(this, tr("Cannot Export"),
                              translated(exported.errorText, exported.error));
        return false;
    }
    if (!exported.issueTexts.empty()) {
        showMessages(tr("Exported"), exported.issueTexts);
    }
    statusBar()->showMessage(tr("Exported to %1").arg(fromUtf8(io::utf8FromPath(target))), 5000);
    return true;
}

QString MainWindow::contextChapter() const
{
    if (currentTable()) {
        return QStringLiteral("12-tables.md");
    }
    const std::string page = currentPage();
    if (page == "overview") {
        return QStringLiteral("01-getting-started.md");
    }
    if (page == "sources") {
        return QStringLiteral("04-machine.md");
    }
    if (page == "scoreboard") {
        return QStringLiteral("07-games.md");
    }
    if (page == "media" || page == "library") {
        return QStringLiteral("10-media.md");
    }
    if (page == "playfield") {
        return QStringLiteral("06-playfield.md");
    }
    if (page == "wiring") {
        return QStringLiteral("05-wiring.md");
    }
    const std::string id = currentId();
    const Component* component = m_game && !id.empty() ? m_game->find(id) : nullptr;
    if (!page.empty()) {
        // The machine's pages, or a variant's.
        return component && component->kind == ComponentKind::Variant
                   ? QStringLiteral("07-games.md")
                   : QStringLiteral("04-machine.md");
    }
    if (!component) {
        return QStringLiteral("02-project-files.md");
    }
    switch (component->kind) {
    case ComponentKind::Variant:
    case ComponentKind::DipSwitch:
        return QStringLiteral("07-games.md");
    case ComponentKind::Rule:
        return QStringLiteral("08-rules.md");
    case ComponentKind::Slide:
        return QStringLiteral("11-slides.md");
    case ComponentKind::PwmEffect:
    case ComponentKind::LedEffect:
        return QStringLiteral("09-effects.md");
    default:
        return QStringLiteral("03-editing.md");
    }
}

HandbookWindow* MainWindow::handbook() const
{
    return m_handbook.data();
}

void MainWindow::showHandbook(const QString& chapter)
{
    if (!m_handbook) {
        m_handbook = new HandbookWindow(this);
        m_handbook->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_handbook->showChapter(chapter.isEmpty() ? contextChapter() : chapter);
    m_handbook->show();
    m_handbook->raise();
    m_handbook->activateWindow();
}

void MainWindow::showAbout()
{
    QMessageBox box(this);
    box.setWindowTitle(tr("About PPUC Config Tool"));
    box.setTextFormat(Qt::RichText);
    box.setText(tr("<b>PPUC Config Tool</b> %1<br>Configures PPUC machines: the boards, "
                   "what is wired to them, and the game's rules.<br>"
                   "<a href=\"https://github.com/PPUC\">github.com/PPUC</a>")
                    .arg(QStringLiteral(PPUC_CONFIG_VERSION)));
    // The PPUC logo, the application's icon (app/icons, packaging/icon/ppuc-logo.png).
    const QIcon logo(QStringLiteral(":/icons/configtool-512.png"));
    if (!logo.isNull()) {
        box.setIconPixmap(logo.pixmap(QSize(128, 128), devicePixelRatioF()));
    }
    box.setStandardButtons(QMessageBox::Ok);
    box.exec();
}

void MainWindow::setGame(model::Game game, std::optional<std::filesystem::path> path,
                         bool modified)
{
    // Loaded to become a variant of the active project, not a project of its own.
    if (m_loadingVariant) {
        m_loadedVariant = std::move(game);
        return;
    }
    parkActive();
    OpenProject added;
    added.serial = m_nextSerial++;
    m_projects.push_back(std::move(added));
    m_active = projectCount() - 1;
    m_game = std::move(game);
    m_path = std::move(path);
    m_history.clear(modified);
    m_diskStamp = m_path ? project::diskStamp(*m_path) : std::string();
    m_ignoredStamp.clear();
    watchDisk();
    refreshIssues();
    if (QTreeWidgetItem* root = rootOf(m_active)) {
        // The other projects fold up, the new one is open.
        for (int index = 0; index < m_tree->topLevelItemCount(); ++index) {
            m_tree->topLevelItem(index)->setExpanded(m_tree->topLevelItem(index) == root);
        }
        m_tree->setCurrentItem(root);
        m_tree->scrollToItem(root);
    }
    refreshEditor();
    updateTitle();
    updateActions();
    saveSession();
}

void MainWindow::parkActive()
{
    // The diagram and the virtual machine are the active project's.
    if (m_wiringDiagram) {
        m_wiringDiagram->close();
    }
    if (m_virtualMachine) {
        m_virtualMachine->close();
    }
    if (m_rulesPlayfield) {
        m_rulesPlayfield->close();
    }
    // The Boards window stays connected; what it compares is the next project.
    if (m_boards) {
        m_boards->refresh();
    }
    if (m_active < 0 || m_active >= projectCount()) {
        return;
    }
    OpenProject& slot = m_projects[static_cast<std::size_t>(m_active)];
    slot.game = std::move(m_game);
    slot.path = std::move(m_path);
    slot.history = std::move(m_history);
    slot.diskStamp = std::move(m_diskStamp);
    slot.ignoredStamp = std::move(m_ignoredStamp);
    m_game.reset();
    m_path.reset();
    m_history = edit::History();
    m_diskStamp.clear();
    m_ignoredStamp.clear();
    m_active = -1;
}

void MainWindow::unpark(int index)
{
    if (index < 0 || index >= projectCount()) {
        return;
    }
    OpenProject& slot = m_projects[static_cast<std::size_t>(index)];
    m_game = std::move(slot.game);
    m_path = std::move(slot.path);
    m_history = std::move(slot.history);
    m_diskStamp = std::move(slot.diskStamp);
    m_ignoredStamp = std::move(slot.ignoredStamp);
    slot.game.reset();
    slot.path.reset();
    slot.history = edit::History();
    m_active = index;
    watchDisk();
}

int MainWindow::projectOf(const QTreeWidgetItem* item) const
{
    while (item && item->parent()) {
        item = item->parent();
    }
    if (!item) {
        return -1;
    }
    const int serial = item->data(0, kProjectRole).toInt();
    for (int index = 0; index < projectCount(); ++index) {
        if (m_projects[static_cast<std::size_t>(index)].serial == serial) {
            return index;
        }
    }
    return -1;
}

QTreeWidgetItem* MainWindow::rootOf(int index) const
{
    if (index < 0 || index >= projectCount()) {
        return nullptr;
    }
    const int serial = m_projects[static_cast<std::size_t>(index)].serial;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        if (m_tree->topLevelItem(i)->data(0, kProjectRole).toInt() == serial) {
            return m_tree->topLevelItem(i);
        }
    }
    return nullptr;
}

bool MainWindow::inActive(const QTreeWidgetItem* item) const
{
    return m_active >= 0 && projectOf(item) == m_active;
}

void MainWindow::activateProject(int index)
{
    if (QTreeWidgetItem* root = rootOf(index); root && index != m_active) {
        root->setExpanded(true);
        m_tree->setCurrentItem(root);
        m_tree->scrollToItem(root);
    }
}

bool MainWindow::closeProject(int index, bool ask)
{
    if (index < 0 || index >= projectCount()) {
        return false;
    }
    activateProject(index);
    if (ask && !maySwitchAway()) {
        return false;
    }
    {
        const QSignalBlocker blocker(m_tree);
        delete rootOf(index);
        m_projects.erase(m_projects.begin() + index);
        m_active = -1;
        if (m_wiringDiagram) {
            m_wiringDiagram->close();
        }
        if (m_virtualMachine) {
            m_virtualMachine->close();
        }
        if (m_rulesPlayfield) {
            m_rulesPlayfield->close();
        }
        m_game.reset();
        m_path.reset();
        m_history = edit::History();
        m_diskStamp.clear();
        m_ignoredStamp.clear();
    }
    watchDisk();
    if (projectCount() > 0) {
        const int next = std::min(index, projectCount() - 1);
        unpark(next);
        refreshIssues(false);
        QTreeWidgetItem* root = rootOf(next);
        {
            const QSignalBlocker blocker(m_tree);
            root->setExpanded(true);
            m_tree->setCurrentItem(root);
        }
        m_navigation.note(placeOf(root));
    } else {
        refreshIssues(false);
    }
    refreshEditor();
    updateTitle();
    updateActions();
    saveSession();
    return true;
}

void MainWindow::saveSession() const
{
    if (!m_sessionEnabled) {
        return;
    }
    QStringList paths;
    int active = -1;
    for (int index = 0; index < projectCount(); ++index) {
        const std::optional<std::filesystem::path>& path =
            index == m_active ? m_path : m_projects[static_cast<std::size_t>(index)].path;
        if (path) {
            if (index == m_active) {
                active = static_cast<int>(paths.size());
            }
            paths << fromUtf8(io::utf8FromPath(*path));
        }
    }
    QSettings settings;
    settings.setValue(kSessionProjectsKey, paths);
    settings.setValue(kSessionActiveKey, active);
}

void MainWindow::restoreSession()
{
    const QSettings settings;
    const QStringList paths = settings.value(kSessionProjectsKey).toStringList();
    const int active = settings.value(kSessionActiveKey, -1).toInt();
    int activeIndex = -1;
    QStringList gone;
    for (int i = 0; i < paths.size(); ++i) {
        // Only projects are remembered. A folder that is no project any more was moved away (into
        // a repository's subfolder, say): opening what is left there would import it as a game
        // folder and say it has no io-boards.yaml, without naming the project that went.
        const QFileInfo remembered(paths.at(i));
        const QString manifest =
            QDir(paths.at(i)).filePath(QStringLiteral("project/manifest.json"));
        if (!remembered.exists() || (remembered.isDir() && !QFileInfo::exists(manifest))) {
            gone << QDir::toNativeSeparators(paths.at(i));
            continue;
        }
        if (openPath(paths.at(i)) && i == active) {
            activeIndex = m_active;
        }
    }
    if (activeIndex >= 0) {
        activateProject(activeIndex);
    }
    if (!gone.isEmpty()) {
        statusBar()->showMessage(tr("Not opened again, no project there any more: %1")
                                     .arg(gone.join(QStringLiteral(", "))),
                                 15000);
    }
    saveSession();
}

void MainWindow::rebuildTree()
{
    // The active project's subtree only; the other projects' stay as they are. What was open
    // and selected stays so: the tree is rebuilt after every edit.
    if (!m_game || m_active < 0) {
        return;
    }
    QTreeWidgetItem* oldRoot = rootOf(m_active);
    std::set<std::string> expanded;
    const std::function<void(QTreeWidgetItem*)> collect = [&](QTreeWidgetItem* item) {
        if (item->isExpanded()) {
            expanded.insert(toUtf8(item->data(0, kIdRole).toString()) + "|" +
                            toUtf8(item->text(0)));
        }
        for (int i = 0; i < item->childCount(); ++i) {
            collect(item->child(i));
        }
    };
    if (oldRoot) {
        collect(oldRoot);
    }
    const bool fresh = oldRoot == nullptr;
    const bool selectionHere = inActive(m_tree->currentItem());
    const std::string selected = selectionHere ? currentId() : std::string();
    const std::string selectedPage = selectionHere ? currentPage() : std::string();
    const std::optional<ComponentKind> selectedTable =
        selectionHere ? currentTable() : std::nullopt;
    // A heading (Boards, Rules) is found again by its place.
    const std::string selectedHeading =
        selectionHere && m_tree->currentItem()->data(0, kHeadingRole).isValid()
            ? placeOf(m_tree->currentItem())
            : std::string();

    const QSignalBlocker blocker(m_tree);
    const int position = oldRoot ? m_tree->indexOfTopLevelItem(oldRoot) : m_tree->topLevelItemCount();
    delete oldRoot;
    std::set<std::string> withErrors;
    for (const validate::Issue& issue : m_issues) {
        if (issue.severity == validate::Severity::Error) {
            withErrors.insert(issue.componentId);
        }
    }
    auto keyOf = [](const QTreeWidgetItem* item) {
        return toUtf8(item->data(0, kIdRole).toString()) + "|" + toUtf8(item->text(0));
    };
    auto addItem = [&](QTreeWidgetItem* parent, const Component& component) {
        auto* item = new QTreeWidgetItem(parent, {ComponentEditor::componentLabel(component)});
        item->setData(0, kIdRole, fromUtf8(component.id));
        // One that mixes three lamps has no color of its own.
        if (component.kind == ComponentKind::Led && !model::mixesLamps(component.fields)) {
            item->setIcon(0, ColorEdit::swatch(
                                 fromUtf8(model::textField(component.fields, "color")), 14, true));
        }
        if (withErrors.count(component.id)) {
            item->setForeground(0, QColor(0xb0, 0x20, 0x20));
        }
        return item;
    };

    // Under a heading of their kind ("Switches"), a part's label without the kind in front:
    // "15 Shooter Lane", not "Switch 15 Shooter Lane", the number bold. One with neither number
    // nor name keeps it.
    const auto dropKind = [](QTreeWidgetItem* item, ComponentKind kind) {
        const QString prefix = ComponentEditor::kindTitle(kind) + QLatin1Char(' ');
        const QString label = item->text(0);
        if (label.startsWith(prefix) && label.size() > prefix.size()) {
            const QString rest = label.mid(prefix.size());
            item->setText(0, rest);
            // Its number in front, bold.
            qsizetype digits = 0;
            while (digits < rest.size() && rest.at(digits).isDigit()) {
                ++digits;
            }
            if (digits > 0) {
                item->setData(0, kBoldPrefixRole, static_cast<int>(digits));
            }
        }
    };
    // Parts under a heading as chosen (partOrder()): by number, or by name, the number next;
    // stable, so equal ones keep the project's order (LEDs their position on the string).
    const QString order = partOrder();
    const auto sortParts = [&](std::vector<QTreeWidgetItem*>& parts) {
        const auto fieldsOf = [&](const QTreeWidgetItem* item) -> const Value& {
            static const Value none;
            const Component* part = m_game->find(toUtf8(item->data(0, kIdRole).toString()));
            return part ? part->fields : none;
        };
        std::stable_sort(parts.begin(), parts.end(), [&](const auto* a, const auto* b) {
            const Value& first = fieldsOf(a);
            const Value& second = fieldsOf(b);
            const int64_t numberA = model::firstLamp(first, -1);
            const int64_t numberB = model::firstLamp(second, -1);
            if (order == QLatin1String("name")) {
                const int byName =
                    QString::localeAwareCompare(fromUtf8(model::textField(first, "description")),
                                                fromUtf8(model::textField(second, "description")));
                if (byName != 0) {
                    return byName < 0;
                }
            }
            return numberA < numberB;
        });
    };
    auto* root = new QTreeWidgetItem(QStringList{fromUtf8(m_game->title())});
    root->setData(0, kIdRole, fromUtf8(m_game->game().id));
    root->setData(0, kProjectRole, m_projects[static_cast<std::size_t>(m_active)].serial);
    // The project's own entry is its start page, the checklist.
    root->setData(0, kPageRole, QStringLiteral("overview"));
    if (m_path) {
        root->setToolTip(0, fromUtf8(io::utf8FromPath(*m_path)));
    }
    QFont bold = root->font(0);
    bold.setBold(true);
    root->setFont(0, bold);
    m_tree->insertTopLevelItem(position, root);

    // The machine: its own fields, its settings, the boards with everything on them, the
    // slides. Keyed "<id>/<page>": the machine's pages and each variant's.
    std::map<std::string, QTreeWidgetItem*> pages;
    auto* machine = new QTreeWidgetItem(root, {ComponentEditor::pageTitle("machine")});
    machine->setData(0, kIdRole, fromUtf8(m_game->game().id));
    machine->setData(0, kPageRole, QStringLiteral("machine"));
    pages[m_game->game().id + "/machine"] = machine;
    pages[m_game->game().id + "/overview"] = root;
    std::map<ComponentKind, QTreeWidgetItem*> headings;
    auto heading = [&](ComponentKind kind, const QString& title, QTreeWidgetItem* under) {
        QTreeWidgetItem*& item = headings[kind];
        if (!item) {
            item = new QTreeWidgetItem(under, {title});
            item->setData(0, kHeadingRole, static_cast<int>(kind));
        }
        return item;
    };
    // The boards first, under a heading of their own: the machine's pages below them. The
    // heading shows the boards as a table.
    heading(ComponentKind::Board, tr("Boards"), machine);
    // The bus master among them, where it is a PPUC/CPU or still has LED strings: a heading for
    // those, since it is no board. It carries the machine's ID, which its strings name.
    QTreeWidgetItem* cpu = nullptr;
    if (model::busMaster(*m_game) == model::BusMaster::Cpu ||
        !m_game->childrenOf(m_game->game().id, ComponentKind::LedString).empty()) {
        cpu = new QTreeWidgetItem(headings[ComponentKind::Board],
                                  {QString::fromLatin1("PPUC/CPU")});
        cpu->setData(0, kHeadingRole, static_cast<int>(ComponentKind::LedString));
        cpu->setData(0, kIdRole, fromUtf8(m_game->game().id));
        cpu->setToolTip(0, tr("The bus master, with four LED ports: LED strings that play effects"));
    }
    // A variant's expert pages with Show all settings.
    const bool allSettings = ComponentEditor::showAllSettings();
    for (const std::string_view page : model::gamePages()) {
        auto* item =
            new QTreeWidgetItem(machine, {ComponentEditor::machinePageTitle(std::string(page))});
        item->setData(0, kIdRole, fromUtf8(m_game->game().id));
        item->setData(0, kPageRole, fromUtf8(std::string(page)));
        pages[m_game->game().id + "/" + std::string(page)] = item;
        // The machine's displays below Displays, every one: a machine may have several DMDs.
        // One not active is grey, and stays there to be switched on.
        if (page == "display") {
            const Value* ini = model::fieldAt(m_game->game().fields, runtime::kGameIni);
            // The machine's monitors first, then each display.
            auto* monitors = new QTreeWidgetItem(item, {ComponentEditor::pageTitle("monitors")});
            monitors->setData(0, kIdRole, fromUtf8(m_game->game().id));
            monitors->setData(0, kPageRole, QStringLiteral("monitors"));
            pages[m_game->game().id + "/monitors"] = monitors;
            for (const std::string& display : model::displayPages()) {
                auto* child = new QTreeWidgetItem(item, {ComponentEditor::pageTitle(display)});
                const std::string section = display.substr(8);
                const auto& dmds = model::dmdSections();
                if (std::find(dmds.begin(), dmds.end(), section) != dmds.end() &&
                    !model::dmdActive(ini, section)) {
                    // Half way from the text to the background, opaque: the palette's own
                    // disabled text may be translucent or meant for another background (macOS's
                    // light mode), and vanish on the tree.
                    const QPalette colors = m_tree->palette();
                    const QColor text = colors.color(QPalette::Active, QPalette::Text);
                    const QColor base = colors.color(QPalette::Active, QPalette::Base);
                    child->setForeground(0, QColor((text.red() + base.red()) / 2,
                                                   (text.green() + base.green()) / 2,
                                                   (text.blue() + base.blue()) / 2));
                    child->setToolTip(0, tr("Not active"));
                }
                child->setData(0, kIdRole, fromUtf8(m_game->game().id));
                child->setData(0, kPageRole, fromUtf8(display));
                pages[m_game->game().id + "/" + display] = child;
            }
            if (fresh) {
                item->setExpanded(true);
            }
        }
    }

    // Every component under what it belongs to (a switch under its board, an LED under its
    // string), in the project's order. One whose parent is not in the project goes under a
    // heading of its own, so that nothing disappears from view.
    std::map<std::string, QTreeWidgetItem*> items;
    // The games of the machine are there even when there is none, to add to.
    heading(ComponentKind::Variant, tr("Variants"), root);
    QTreeWidgetItem* orphans = nullptr;
    std::map<std::string, QTreeWidgetItem*> ledEffectGroups;
    std::vector<const Component*> pending;
    for (const Component& component : m_game->components()) {
        pending.push_back(&component);
    }
    for (int pass = 0; pass < 4 && !pending.empty(); ++pass) {
        std::vector<const Component*> later;
        for (const Component* component : pending) {
            // Rules are under the variants they run in, below.
            if (component->kind == ComponentKind::Rule) {
                continue;
            }
            const std::string_view parentKey = model::kindInfo(component->kind).parentKey;
            QTreeWidgetItem* parent = nullptr;
            if (parentKey.empty()) {
                if (component->kind == ComponentKind::DipSwitch) {
                    parent = heading(ComponentKind::DipSwitch, tr("DIP Switches"), root);
                } else if (component->kind == ComponentKind::Rule) {
                    parent = heading(ComponentKind::Rule, tr("Rules"), root);
                } else if (component->kind == ComponentKind::Slide) {
                    parent = heading(ComponentKind::Slide, tr("Slides"), machine);
                } else if (component->kind == ComponentKind::Variant) {
                    parent = heading(ComponentKind::Variant, tr("Variants"), root);
                } else if (component->kind == ComponentKind::Board) {
                    parent = heading(ComponentKind::Board, tr("Boards"), machine);
                } else {
                    parent = machine;
                }
            } else {
                const Value* reference = component->fields.find(parentKey);
                const auto found = reference ? items.find(reference->text()) : items.end();
                if (found != items.end()) {
                    parent = found->second;
                    // A string's effects under a heading of their own, before its LEDs.
                    if (component->kind == ComponentKind::LedEffect) {
                        QTreeWidgetItem*& group = ledEffectGroups[reference->text()];
                        if (!group) {
                            group = new QTreeWidgetItem({tr("Effects")});
                            parent->insertChild(0, group);
                            group->setData(0, kHeadingRole,
                                           static_cast<int>(ComponentKind::LedEffect));
                            group->setData(0, kIdRole, fromUtf8(reference->text()));
                        }
                        parent = group;
                    }
                } else if (cpu && model::isOnCpu(*m_game, *component)) {
                    parent = cpu;
                } else if (reference && reference->isString() &&
                           m_game->find(reference->text()) && pass < 3) {
                    later.push_back(component);
                    continue;
                } else {
                    if (!orphans) {
                        orphans = new QTreeWidgetItem(root, {tr("Not placed")});
                    }
                    parent = orphans;
                }
            }
            QTreeWidgetItem* item = addItem(parent, *component);
            if (component->kind == ComponentKind::LedEffect && parent != orphans) {
                dropKind(item, ComponentKind::LedEffect);
            }
            if (cpu && parent == cpu) {
                dropKind(item, ComponentKind::LedString);
            }
            items[component->id] = item;
            // A variant's settings, a page each, before its DIP switches: those of its engine.
            if (component->kind == ComponentKind::Variant) {
                const std::vector<std::string_view> variantPages = model::shownVariantPages(
                    runtime::variantEngine(*component), component->fields, allSettings);
                for (const std::string_view page : variantPages) {
                    auto* pageItem = new QTreeWidgetItem(
                        item, {ComponentEditor::pageTitle(std::string(page))});
                    pageItem->setData(0, kIdRole, fromUtf8(component->id));
                    pageItem->setData(0, kPageRole, fromUtf8(std::string(page)));
                    pages[component->id + "/" + std::string(page)] = pageItem;
                }
            }
            // The connector a device is on, by its number as config-tool counts them.
            const Value* board = component->fields.find("board");
            const Component* boardComponent =
                board && board->isString() ? m_game->find(board->text()) : nullptr;
            if (boardComponent && component->fields.find("port")) {
                item->setToolTip(
                    0, tr("Connector %1")
                           .arg(fromUtf8(model::portLabel(
                               model::pinTypeName(*boardComponent),
                               static_cast<int>(model::intField(component->fields, "port"))))));
            }
        }
        pending = std::move(later);
    }
    // A board's devices under a heading for each kind, folded like a string's LEDs: switches,
    // outputs, the LED strings and the matrices. Within a heading in the project's order, or
    // as sorted (partOrder()); a heading only where the board has some.
    const ComponentKind deviceKinds[] = {ComponentKind::Switch, ComponentKind::SwitchMatrix,
                                         ComponentKind::Output, ComponentKind::LedString,
                                         ComponentKind::LampMatrix};
    for (const Component* board : m_game->ofKind(ComponentKind::Board)) {
        const auto found = items.find(board->id);
        if (found == items.end()) {
            continue;
        }
        QTreeWidgetItem* boardItem = found->second;
        std::map<ComponentKind, std::vector<QTreeWidgetItem*>> grouped;
        for (int i = boardItem->childCount() - 1; i >= 0; --i) {
            QTreeWidgetItem* child = boardItem->child(i);
            const Component* device =
                child->data(0, kHeadingRole).isValid()
                    ? nullptr
                    : m_game->find(toUtf8(child->data(0, kIdRole).toString()));
            if (device && std::find(std::begin(deviceKinds), std::end(deviceKinds),
                                    device->kind) != std::end(deviceKinds)) {
                boardItem->takeChild(i);
                grouped[device->kind].insert(grouped[device->kind].begin(), child);
            }
        }
        for (const ComponentKind kind : deviceKinds) {
            const auto devices = grouped.find(kind);
            if (devices == grouped.end()) {
                continue;
            }
            auto* groupItem = new QTreeWidgetItem(boardItem, {TableEditor::tableTitle(kind)});
            groupItem->setData(0, kHeadingRole, static_cast<int>(kind));
            groupItem->setData(0, kIdRole, fromUtf8(board->id));
            groupItem->setToolTip(
                0, tr("%n on this board", nullptr, static_cast<int>(devices->second.size())));
            sortParts(devices->second);
            for (QTreeWidgetItem* child : devices->second) {
                dropKind(child, kind);
                groupItem->addChild(child);
            }
        }
    }
    // A string's LEDs by their position on it, the project's order where two share one (a
    // segment LED under a lamp); then sorted as chosen, this order where that leaves a tie.
    for (const Component* string : m_game->ofKind(ComponentKind::LedString)) {
        const auto found = items.find(string->id);
        if (found == items.end()) {
            continue;
        }
        QTreeWidgetItem* stringItem = found->second;
        std::vector<std::pair<int64_t, QTreeWidgetItem*>> leds;
        for (int i = 0; i < stringItem->childCount(); ++i) {
            QTreeWidgetItem* child = stringItem->child(i);
            const Component* led = m_game->find(toUtf8(child->data(0, kIdRole).toString()));
            if (led && led->kind == ComponentKind::Led &&
                !child->data(0, kHeadingRole).isValid()) {
                leds.emplace_back(model::intField(led->fields, "ledNumber", -1), child);
            }
        }
        std::stable_sort(leds.begin(), leds.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [position, child] : leds) {
            stringItem->removeChild(child);
        }
        if (leds.empty()) {
            continue;
        }
        std::vector<QTreeWidgetItem*> sorted;
        for (const auto& [position, child] : leds) {
            sorted.push_back(child);
        }
        sortParts(sorted);
        // Under a heading of their own, after the effects: a long string's LEDs fold away.
        auto* group = new QTreeWidgetItem(stringItem, {tr("LEDs")});
        group->setData(0, kHeadingRole, static_cast<int>(ComponentKind::Led));
        group->setData(0, kIdRole, fromUtf8(string->id));
        group->setToolTip(0, tr("%n LED(s) on this string", nullptr, static_cast<int>(leds.size())));
        for (QTreeWidgetItem* child : sorted) {
            dropKind(child, ComponentKind::Led);
            group->addChild(child);
        }
    }

    // The rules, under every variant they run in: its effects, and a custom game's own rules.
    // A rule in several variants is under each; one that runs in none under "Rules".
    const std::vector<const Component*> rules = m_game->ofKind(ComponentKind::Rule);
    std::set<std::string> placedRules;
    for (const Component* variant : runtime::variants(*m_game)) {
        QTreeWidgetItem* variantItem = items.count(variant->id) ? items[variant->id] : nullptr;
        if (!variantItem) {
            continue;
        }
        // Game rules only in a script game. A fixed array cut short rather than a vector
        // grown by push_back, which GCC 13 misreads as out of bounds (-Warray-bounds).
        const std::pair<const char*, QString> allGroups[] = {
            {runtime::kRuleEffect, tr("Effects")}, {runtime::kRuleGame, tr("Game Rules")}};
        const std::span<const std::pair<const char*, QString>> groups(
            allGroups, runtime::variantEngine(*variant) == "script" ? 2 : 1);
        int insertAt = static_cast<int>(
            model::shownVariantPages(runtime::variantEngine(*variant), variant->fields,
                                     allSettings)
                .size());
        for (const auto& [role, title] : groups) {
            auto* group = new QTreeWidgetItem({title});
            variantItem->insertChild(insertAt++, group);
            group->setData(0, kHeadingRole, static_cast<int>(ComponentKind::Rule));
            group->setData(0, kIdRole, fromUtf8(variant->id));
            group->setData(0, kRuleRoleRole, QString::fromLatin1(role));
            for (const Component* rule : rules) {
                if (runtime::ruleRole(*rule) == role &&
                    runtime::ruleRunsIn(*m_game, *rule, variant->id)) {
                    items[rule->id] = addItem(group, *rule);
                    placedRules.insert(rule->id);
                }
            }
        }
    }
    for (const Component* rule : rules) {
        if (!placedRules.count(rule->id)) {
            items[rule->id] = addItem(heading(ComponentKind::Rule, tr("Rules"), root), *rule);
        }
    }

    // All components of a kind as a table, for changing many at once: the machine's parts under
    // the machine, the variants' (rules, DIP switches) under the variants.
    QTreeWidgetItem* machineSummaries = nullptr;
    QTreeWidgetItem* variantSummaries = nullptr;
    std::map<ComponentKind, QTreeWidgetItem*> tableItems;
    for (const ComponentKind kind : TableEditor::tableKinds()) {
        const std::size_t count = m_game->ofKind(kind).size();
        if (count == 0) {
            continue;
        }
        const bool ofVariants = kind == ComponentKind::Rule || kind == ComponentKind::DipSwitch;
        QTreeWidgetItem*& summaries = ofVariants ? variantSummaries : machineSummaries;
        if (!summaries) {
            summaries = new QTreeWidgetItem(
                ofVariants ? heading(ComponentKind::Variant, tr("Variants"), root) : machine,
                {tr("Summaries")});
        }
        auto* item = new QTreeWidgetItem(
            summaries, {tr("%1 (%2)").arg(TableEditor::tableTitle(kind)).arg(count)});
        item->setData(0, kTableRole, static_cast<int>(kind));
        tableItems[kind] = item;
    }

    // The library: every file of the project, last.
    auto* libraryItem = new QTreeWidgetItem(root, {ComponentEditor::pageTitle("library")});
    libraryItem->setData(0, kIdRole, fromUtf8(m_game->game().id));
    libraryItem->setData(0, kPageRole, QStringLiteral("library"));
    pages[m_game->game().id + "/library"] = libraryItem;

    const std::function<void(QTreeWidgetItem*)> reopen = [&](QTreeWidgetItem* item) {
        if (!fresh && expanded.count(keyOf(item))) {
            item->setExpanded(true);
        }
        for (int i = 0; i < item->childCount(); ++i) {
            reopen(item->child(i));
        }
    };
    reopen(root);
    if (fresh) {
        root->setExpanded(true);
        machine->setExpanded(true);
        headings[ComponentKind::Board]->setExpanded(true);
        headings[ComponentKind::Variant]->setExpanded(true);
    }
    // In this project's subtree: another project has the same headings.
    QTreeWidgetItem* again = nullptr;
    const std::function<void(QTreeWidgetItem*)> findHeading = [&](QTreeWidgetItem* item) {
        if (!again && item->data(0, kHeadingRole).isValid() && placeOf(item) == selectedHeading) {
            again = item;
        }
        for (int i = 0; i < item->childCount() && !again; ++i) {
            findHeading(item->child(i));
        }
    };
    if (!selectedHeading.empty()) {
        findHeading(root);
    }
    if (again) {
        m_tree->setCurrentItem(again);
    } else if (selectedTable && tableItems.count(*selectedTable)) {
        m_tree->setCurrentItem(tableItems[*selectedTable]);
    } else if (!selectedPage.empty() && pages.count(selected + "/" + selectedPage)) {
        m_tree->setCurrentItem(pages[selected + "/" + selectedPage]);
    } else if (!selected.empty()) {
        if (const auto found = items.find(selected); found != items.end()) {
            m_tree->setCurrentItem(found->second);
        } else if (selected == m_game->game().id) {
            m_tree->setCurrentItem(root);
        }
    }
}

void MainWindow::showStepIssues(validate::Step step, bool errors)
{
    m_issueFilter = std::make_pair(step, errors);
    applyIssueFilter();
    m_issuesDock->show();
    m_issuesDock->raise();
    // And to the first of them, as a click on it in the list goes.
    for (int row = 0; row < m_issueList->count(); ++row) {
        QListWidgetItem* item = m_issueList->item(row);
        if (!item->isHidden()) {
            m_issueList->setCurrentItem(item);
            m_issueList->scrollToItem(item);
            showIssue(toUtf8(item->data(kIdRole).toString()),
                      toUtf8(item->data(kFieldRole).toString()), item->data(kLineRole).toInt());
            return;
        }
    }
}

void MainWindow::applyIssueFilter()
{
    int shown = 0;
    for (int row = 0; row < m_issueList->count(); ++row) {
        QListWidgetItem* item = m_issueList->item(row);
        const bool hide =
            m_issueFilter &&
            (item->data(kStepRole).toInt() != static_cast<int>(m_issueFilter->first) ||
             item->data(kErrorRole).toBool() != m_issueFilter->second);
        item->setHidden(hide);
        shown += hide ? 0 : 1;
    }
    // Fixed all: the whole list again.
    if (m_issueFilter && shown == 0) {
        m_issueFilter.reset();
        applyIssueFilter();
        return;
    }
    if (!m_issueFilter) {
        m_issueFilterBar->hide();
        return;
    }
    QString step;
    switch (m_issueFilter->first) {
    case validate::Step::Machine:
        step = tr("Machine");
        break;
    case validate::Step::Wiring:
        step = tr("Wiring");
        break;
    case validate::Step::Games:
        step = tr("Games");
        break;
    case validate::Step::TestRun:
        step = tr("Test run");
        break;
    }
    m_issueFilterLabel->setText(m_issueFilter->second
                                    ? tr("%1: %n error(s) only.", nullptr, shown).arg(step)
                                    : tr("%1: %n warning(s) only.", nullptr, shown).arg(step));
    m_issueFilterBar->show();
}

void MainWindow::refreshIssues(bool rebuild)
{
    m_issues = m_game ? validate::validate(*m_game) : std::vector<validate::Issue>();
    // Rules made with Blockly: is their Lua what their blocks make?
    if (m_game) {
        for (validate::Issue& issue : blockly::issues(*m_game)) {
            m_issues.push_back(std::move(issue));
        }
    }
    // What a run of the virtual machine found, while its window is open.
    if (m_game && m_virtualMachine) {
        for (const validate::Issue& issue : m_virtualMachine->issues()) {
            m_issues.push_back(issue);
        }
    }
    // The boards on the bus against the project's, while the Boards window is connected.
    if (m_game && m_boards) {
        for (const validate::Issue& issue : m_boards->issues()) {
            m_issues.push_back(issue);
        }
    }
    m_issueList->clear();
    int errors = 0;
    for (const validate::Issue& issue : m_issues) {
        const bool error = issue.severity == validate::Severity::Error;
        errors += error ? 1 : 0;
        const Component* component = m_game->find(issue.componentId);
        const QString where = component && component->kind != ComponentKind::Game
                                  ? ComponentEditor::componentLabel(*component) + QStringLiteral(": ")
                                  : QString();
        auto* item =
            new QListWidgetItem(style()->standardIcon(error ? QStyle::SP_MessageBoxCritical
                                                            : QStyle::SP_MessageBoxWarning),
                                where + translated(issue.text, issue.message), m_issueList);
        item->setData(kIdRole, fromUtf8(issue.componentId));
        item->setData(kLineRole, issue.line);
        item->setData(kFieldRole, fromUtf8(issue.field));
        item->setData(kStepRole, static_cast<int>(validate::stepOf(*m_game, issue)));
        item->setData(kErrorRole, error);
        item->setToolTip(tr("Click to go where it is fixed."));
    }
    applyIssueFilter();
    // Rebuilt for the marks of components with errors.
    if (rebuild) {
        rebuildTree();
    }
    const int warnings = static_cast<int>(m_issues.size()) - errors;
    statusBar()->showMessage(m_issues.empty()
                                 ? tr("No issues.")
                                 : tr("%1 error(s), %2 warning(s); see Issues.")
                                       .arg(errors)
                                       .arg(warnings));
}

void MainWindow::refreshEditor()
{
    updateGameColors();
    if (const std::optional<ComponentKind> kind = currentTable(); kind && m_game) {
        m_tableEditor->show(&*m_game, *kind);
        m_tableEditor->setIssues(m_issues);
        m_stack->setCurrentWidget(m_tableEditor);
        return;
    }
    m_stack->setCurrentWidget(m_editor);
    const std::string id = currentId();
    m_editor->show(m_game ? &*m_game : nullptr, id, currentPage());
    m_editor->setIssues(m_issues);
}

void MainWindow::updateActions()
{
    m_undo->setEnabled(m_history.canUndo());
    m_redo->setEnabled(m_history.canRedo());
    m_undo->setText(
        m_history.canUndo()
            ? tr("&Undo %1").arg(translated(m_history.undoLabelText(), m_history.undoLabel()))
            : tr("&Undo"));
    m_redo->setText(
        m_history.canRedo()
            ? tr("&Redo %1").arg(translated(m_history.redoLabelText(), m_history.redoLabel()))
            : tr("&Redo"));
    const std::string id = currentId();
    const Component* component = m_game && !id.empty() ? m_game->find(id) : nullptr;
    m_delete->setEnabled(component && component->kind != ComponentKind::Game);
    m_copy->setEnabled(m_game.has_value());
    m_paste->setEnabled(m_game.has_value());
    m_duplicate->setEnabled(m_game.has_value());
    if (m_closeProject) {
        m_closeProject->setEnabled(m_game.has_value());
        m_addVariant->setEnabled(m_game.has_value());
        m_playPpuc->setEnabled(m_game.has_value());
        m_playVpx->setEnabled(m_game.has_value());
        m_exportStick->setEnabled(m_game.has_value());
        m_writeAgents->setEnabled(m_game.has_value());
        m_collaborate->setEnabled(m_game.has_value());
    }
    if (m_back) {
        m_back->setEnabled(m_navigation.canGoBack());
        m_forward->setEnabled(m_navigation.canGoForward());
    }
}

std::vector<std::string> MainWindow::selectedParts() const
{
    if (!m_game) {
        return {};
    }
    if (m_stack->currentWidget() == m_tableEditor) {
        return m_tableEditor->selectedIds();
    }
    const std::string id = currentId();
    const Component* component = id.empty() ? nullptr : m_game->find(id);
    if (!component || component->kind == ComponentKind::Game) {
        return {};
    }
    return {id};
}

void MainWindow::copyParts(const std::vector<std::string>& ids)
{
    if (!m_game || ids.empty()) {
        return;
    }
    const std::string copy = edit::copyComponents(*m_game, ids);
    auto* data = new QMimeData;
    data->setData(QString::fromLatin1(kPartsMimeType), QByteArray::fromStdString(copy));
    data->setText(fromUtf8(copy));
    QGuiApplication::clipboard()->setMimeData(data);
    statusBar()->showMessage(tr("%n part(s) copied, with what belongs to them.", nullptr,
                                static_cast<int>(ids.size())),
                             5000);
}

std::vector<std::string> MainWindow::pasteParts()
{
    if (!m_game) {
        return {};
    }
    const QMimeData* data = QGuiApplication::clipboard()->mimeData();
    std::string text;
    if (data && data->hasFormat(QString::fromLatin1(kPartsMimeType))) {
        text = data->data(QString::fromLatin1(kPartsMimeType)).toStdString();
    } else if (data && data->hasText()) {
        text = toUtf8(data->text());
    }
    if (!edit::isCopiedComponents(text)) {
        statusBar()->showMessage(tr("The clipboard holds no parts of a game."), 5000);
        return {};
    }
    // Onto what is chosen: the table's first selected row, else the tree's part.
    const std::vector<std::string> chosen = selectedParts();
    const std::string target = chosen.empty() ? currentId() : chosen.front();
    edit::PasteResult pasted = edit::pasteComponents(*m_game, text, target);
    if (!pasted.error.empty()) {
        showMessages(tr("Cannot Paste"), {pasted.errorText});
        return {};
    }
    const std::vector<std::string> ids = pasted.newIds;
    applyEdit(std::move(pasted.command));
    if (!pasted.noteTexts.empty()) {
        showMessages(tr("Pasted"), pasted.noteTexts);
    }
    if (m_stack->currentWidget() == m_tableEditor) {
        QTimer::singleShot(0, this, [this, ids] { m_tableEditor->selectIds(ids); });
    } else if (!ids.empty()) {
        QTimer::singleShot(0, this, [this, id = ids.front()] { selectComponent(id); });
    }
    return ids;
}

void MainWindow::updateTitle()
{
    QString title = tr("PPUC Config Tool");
    if (m_game) {
        const QString name = m_path ? QFileInfo(fromUtf8(io::utf8FromPath(*m_path))).fileName()
                                    : tr("%1 (not saved)").arg(fromUtf8(m_game->title()));
        title = name + QStringLiteral("[*] - ") + title;
    }
    setWindowTitle(title);
    setWindowModified(isModified());
}

bool MainWindow::maySwitchAway()
{
    if (!isModified()) {
        return true;
    }
    const QMessageBox::StandardButton answer = QMessageBox::warning(
        this, tr("Unsaved Changes"), tr("Save the changes to %1?").arg(fromUtf8(m_game->title())),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save) {
        return save();
    }
    return answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    // Not while a save runs the event loop (saveTo()).
    if (m_saving) {
        event->ignore();
        return;
    }
    // The open project files are opened again at the next start; first every unsaved project
    // is asked about.
    saveSession();
    for (int index = 0; index < projectCount(); ++index) {
        const bool modified = index == m_active
                                  ? isModified()
                                  : m_projects[static_cast<std::size_t>(index)].history.isModified();
        if (!modified) {
            continue;
        }
        activateProject(index);
        if (!maySwitchAway()) {
            event->ignore();
            return;
        }
    }
    saveSession();
    event->accept();
}

void MainWindow::showMessages(const QString& title, const std::vector<text::Message>& messages)
{
    const QStringList lines = translated(messages);
    // Not modal: what an import noted is worth reading beside the game, not in its way.
    auto* box = new QMessageBox(QMessageBox::Information, title, title, QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setInformativeText(lines.join(QLatin1Char('\n')));
    box->open();
}

QString MainWindow::authorName() const
{
    const QString name = QSettings().value(QStringLiteral("projects/author")).toString();
    if (!name.isEmpty()) {
        return name;
    }
    return qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME"));
}

} // namespace ppucconfig::app
