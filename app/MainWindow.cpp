#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QHeaderView>
#include <QKeySequence>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QTreeWidget>

#include <map>

#include "import/ContentImport.h"
#include "io/Utf8Path.h"
#include "model/BoardTypes.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;
using value::Value;

namespace {

constexpr int kIdRole = Qt::UserRole;
constexpr int kKeyRole = Qt::UserRole + 1;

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

QString kindTitle(ComponentKind kind)
{
    switch (kind) {
    case ComponentKind::Game:
        return MainWindow::tr("Game");
    case ComponentKind::Board:
        return MainWindow::tr("Board");
    case ComponentKind::Switch:
        return MainWindow::tr("Switch");
    case ComponentKind::Output:
        return MainWindow::tr("Output");
    case ComponentKind::PwmEffect:
        return MainWindow::tr("Effect");
    case ComponentKind::LedString:
        return MainWindow::tr("LED String");
    case ComponentKind::Led:
        return MainWindow::tr("LED");
    case ComponentKind::LedEffect:
        return MainWindow::tr("LED Effect");
    case ComponentKind::SwitchMatrix:
        return MainWindow::tr("Switch Matrix");
    case ComponentKind::MatrixSwitch:
        return MainWindow::tr("Matrix Switch");
    case ComponentKind::LampMatrix:
        return MainWindow::tr("Lamp Matrix");
    case ComponentKind::MatrixLamp:
        return MainWindow::tr("Matrix Lamp");
    case ComponentKind::DipSwitch:
        return MainWindow::tr("DIP Switch");
    case ComponentKind::Rule:
        return MainWindow::tr("Rule");
    }
    return {};
}

// "Switch 23 Left Outlane", "Rule 10 attract".
QString componentLabel(const Component& component)
{
    const Value& fields = component.fields;
    const QString number = fields.find("number")
                               ? QString::number(model::intField(fields, "number"))
                               : (component.kind == ComponentKind::Rule
                                      ? QString::number(model::intField(fields, "weight"))
                                      : QString());
    const QString name = fromUtf8(model::textField(
        fields, component.kind == ComponentKind::Rule ? "title" : "description"));
    QString label = kindTitle(component.kind);
    if (!number.isEmpty()) {
        label += QLatin1Char(' ') + number;
    }
    if (!name.isEmpty()) {
        label += QLatin1Char(' ') + name;
    }
    if (!model::isEnabled(fields)) {
        label += QLatin1Char(' ') + MainWindow::tr("(disabled)");
    }
    return label;
}

// A field as text for the table: a scalar as it is, anything else in short.
QString fieldText(const Value& value)
{
    switch (value.type()) {
    case Value::Type::Null:
        return {};
    case Value::Type::Scalar:
        return fromUtf8(value.text());
    case Value::Type::List:
        return MainWindow::tr("(%n item(s))", nullptr, static_cast<int>(value.items().size()));
    case Value::Type::Map:
        return MainWindow::tr("(%n entries)", nullptr, static_cast<int>(value.members().size()));
    }
    return {};
}

} // namespace

MainWindow::MainWindow()
{
    auto* splitter = new QSplitter(this);
    m_tree = new QTreeWidget(splitter);
    m_tree->setHeaderHidden(true);
    m_fields = new QTableWidget(0, 2, splitter);
    m_fields->setHorizontalHeaderLabels({tr("Field"), tr("Value")});
    m_fields->horizontalHeader()->setStretchLastSection(true);
    m_fields->verticalHeader()->hide();
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    setCentralWidget(splitter);

    connect(m_tree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem* item, QTreeWidgetItem*) {
                showComponent(item ? toUtf8(item->data(0, kIdRole).toString()) : std::string());
            });
    connect(m_fields, &QTableWidget::itemChanged, this, &MainWindow::fieldEdited);

    createMenus();
    resize(1100, 700);
    updateTitle();
    statusBar()->showMessage(tr("Open a project, or import a game folder."));
}

void MainWindow::createMenus()
{
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New Project"), QKeySequence::New, this, &MainWindow::newProject);
    file->addAction(tr("&Open..."), QKeySequence::Open, this, &MainWindow::openProjectFile);
    file->addAction(tr("&Import Game Folder..."), this, &MainWindow::importGameFolder);
    file->addAction(tr("Import From config-tool &Content..."), this, &MainWindow::importContent);
    file->addSeparator();
    file->addAction(tr("&Save"), QKeySequence::Save, this, [this] { save(); });
    file->addAction(tr("Save &As..."), QKeySequence::SaveAs, this, [this] { saveAs(); });
    file->addSeparator();
    file->addAction(tr("Export Game To &Folder..."), this, &MainWindow::exportToFolder);
    file->addAction(tr("Export Game As &Zip..."), this, &MainWindow::exportToZip);
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&About"), this, &MainWindow::showAbout);
}

bool MainWindow::openPath(const QString& path)
{
    project::OpenResult opened = project::openProject(toPath(path));
    if (!opened.game) {
        showMessages(tr("Cannot Open"), opened.messages);
        return false;
    }
    // A game folder that was imported has no project file yet: Save asks where it goes.
    std::optional<std::filesystem::path> projectPath;
    if (!opened.imported) {
        projectPath = toPath(path);
    }
    setGame(std::move(*opened.game), projectPath);
    setModified(opened.imported);
    if (!opened.messages.empty()) {
        showMessages(opened.imported ? tr("Imported") : tr("Opened"), opened.messages);
    }
    return true;
}

void MainWindow::newProject()
{
    if (!maySwitchAway()) {
        return;
    }
    setGame(runtime::newGame(toUtf8(tr("New Game"))), std::nullopt);
    setModified(true);
}

void MainWindow::openProjectFile()
{
    if (!maySwitchAway()) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Project"), QString(),
        tr("PPUC projects (*.ppuc);;Zipped game folders (*.zip);;All files (*)"));
    if (!path.isEmpty()) {
        openPath(path);
    }
}

void MainWindow::importGameFolder()
{
    if (!maySwitchAway()) {
        return;
    }
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Import Game Folder (the folder with io-boards.yaml)"));
    if (!path.isEmpty()) {
        openPath(path);
    }
}

void MainWindow::importContent()
{
    if (!maySwitchAway()) {
        return;
    }
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Import From config-tool Content (the folder with node/, media/ and file/)"));
    if (path.isEmpty()) {
        return;
    }
    const std::filesystem::path folder = toPath(path);
    if (!dcd::isContentFolder(folder)) {
        QMessageBox::warning(this, tr("Cannot Import"),
                             tr("%1 is not a content export of config-tool: it has no node "
                                "folder with JSON files.")
                                 .arg(path));
        return;
    }
    std::string error;
    const std::vector<dcd::ContentGame> games = dcd::listContentGames(folder, &error);
    if (games.empty()) {
        QMessageBox::warning(this, tr("Cannot Import"),
                             error.empty() ? tr("There is no game in %1.").arg(path)
                                           : fromUtf8(error));
        return;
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
            tr("The folder holds more than one game. Import:"), titles, 0, false, &ok);
        if (!ok) {
            return;
        }
        chosen = games[static_cast<std::size_t>(titles.indexOf(title))].uuid;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    dcd::ContentImportResult imported = dcd::importContent(folder, chosen);
    QApplication::restoreOverrideCursor();
    if (!imported.game) {
        showMessages(tr("Cannot Import"), imported.messages);
        return;
    }
    setGame(std::move(*imported.game), std::nullopt);
    setModified(true);
    if (!imported.messages.empty()) {
        showMessages(tr("Imported"), imported.messages);
    }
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
    return saveTo(toPath(path));
}

bool MainWindow::saveTo(const std::filesystem::path& path)
{
    project::SaveOptions options;
    options.toolVersion = PPUC_CONFIG_VERSION;
    options.author = toUtf8(authorName());
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const project::SaveResult saved = project::saveProject(*m_game, path, options);
    QApplication::restoreOverrideCursor();
    if (!saved.ok) {
        QMessageBox::critical(this, tr("Cannot Save"), fromUtf8(saved.error));
        return false;
    }
    m_path = path;
    setModified(false);
    statusBar()->showMessage(tr("Saved; %n component(s) changed.", nullptr, saved.stamped), 5000);
    return true;
}

void MainWindow::exportToFolder()
{
    if (!m_game) {
        return;
    }
    const QString path = QFileDialog::getExistingDirectory(
        this, tr("Export Game To Folder (for example the 'ppuc' folder of a USB stick)"));
    if (!path.isEmpty()) {
        exportTo(toPath(path));
    }
}

void MainWindow::exportToZip()
{
    if (!m_game) {
        return;
    }
    QString path = QFileDialog::getSaveFileName(this, tr("Export Game As Zip"),
                                                fromUtf8(m_game->title()) + QLatin1String(".zip"),
                                                tr("Zip archives (*.zip)"));
    if (path.isEmpty()) {
        return;
    }
    if (!path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) {
        path += QLatin1String(".zip");
    }
    exportTo(toPath(path));
}

void MainWindow::exportTo(const std::filesystem::path& target)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const project::ExportResult exported = project::exportForDistribution(*m_game, target);
    QApplication::restoreOverrideCursor();
    if (!exported.ok) {
        QMessageBox::critical(this, tr("Cannot Export"), fromUtf8(exported.error));
        return;
    }
    if (!exported.issues.empty()) {
        showMessages(tr("Exported"), exported.issues);
    }
    statusBar()->showMessage(tr("Exported to %1").arg(fromUtf8(io::utf8FromPath(target))), 5000);
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("About PPUC Config Tool"),
                       tr("<b>PPUC Config Tool</b> %1<br>Configures PPUC machines: the boards, "
                          "what is wired to them, and the game's rules.<br>"
                          "<a href=\"https://github.com/PPUC\">github.com/PPUC</a>")
                           .arg(QStringLiteral(PPUC_CONFIG_VERSION)));
}

void MainWindow::setGame(model::Game game, std::optional<std::filesystem::path> path)
{
    m_game = std::move(game);
    m_path = std::move(path);
    m_shownId.clear();
    rebuildTree();
    updateTitle();
    updateStatus();
}

void MainWindow::rebuildTree()
{
    m_tree->clear();
    if (!m_game) {
        return;
    }
    auto addItem = [](QTreeWidgetItem* parent, const Component& component) {
        auto* item = new QTreeWidgetItem(parent, {componentLabel(component)});
        item->setData(0, kIdRole, fromUtf8(component.id));
        return item;
    };

    auto* root = new QTreeWidgetItem(m_tree, {fromUtf8(m_game->title())});
    root->setData(0, kIdRole, fromUtf8(m_game->game().id));

    // Every component under what it belongs to (a switch under its board, an LED under its
    // string), in the project's order. One whose parent is not in the project goes under a
    // heading of its own, so that nothing disappears from view.
    std::map<std::string, QTreeWidgetItem*> items;
    std::vector<const Component*> pending;
    for (const Component& component : m_game->components()) {
        pending.push_back(&component);
    }
    QTreeWidgetItem* dipSwitches = nullptr;
    QTreeWidgetItem* rules = nullptr;
    QTreeWidgetItem* orphans = nullptr;
    // Parents come before their children in a file the tool wrote, but not necessarily in one
    // it imported; a few passes place them all.
    for (int pass = 0; pass < 4 && !pending.empty(); ++pass) {
        std::vector<const Component*> later;
        for (const Component* component : pending) {
            const std::string_view parentKey = model::kindInfo(component->kind).parentKey;
            QTreeWidgetItem* parent = nullptr;
            if (parentKey.empty()) {
                if (component->kind == ComponentKind::DipSwitch) {
                    if (!dipSwitches) {
                        dipSwitches = new QTreeWidgetItem(root, {tr("DIP Switches")});
                    }
                    parent = dipSwitches;
                } else if (component->kind == ComponentKind::Rule) {
                    if (!rules) {
                        rules = new QTreeWidgetItem(root, {tr("Rules")});
                    }
                    parent = rules;
                } else {
                    parent = root;
                }
            } else {
                const Value* reference = component->fields.find(parentKey);
                const auto it = reference ? items.find(reference->text()) : items.end();
                if (it != items.end()) {
                    parent = it->second;
                } else if (reference && reference->isString() && m_game->find(reference->text()) &&
                           pass < 3) {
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
            items[component->id] = item;
            // The connector a device is on, as printed on the board.
            const Value* board = component->fields.find("board");
            const Component* boardComponent =
                board && board->isString() ? m_game->find(board->text()) : nullptr;
            if (boardComponent && component->fields.find("port")) {
                item->setToolTip(
                    0, fromUtf8(model::portLabel(
                           model::textField(boardComponent->fields, "type"),
                           static_cast<int>(model::intField(component->fields, "port")))));
            }
        }
        pending = std::move(later);
    }
    root->setExpanded(true);
    m_tree->setCurrentItem(root);
}

void MainWindow::showComponent(const std::string& id)
{
    m_shownId = id;
    m_filling = true;
    m_fields->setRowCount(0);
    const Component* component = m_game ? m_game->find(id) : nullptr;
    if (component) {
        for (const Value::Member& member : component->fields.members()) {
            const int row = m_fields->rowCount();
            m_fields->insertRow(row);
            auto* key = new QTableWidgetItem(fromUtf8(member.first));
            key->setFlags(key->flags() & ~Qt::ItemIsEditable);
            QString text = fieldText(member.second);
            // A reference shows what it names; it is changed in the editors per kind.
            const bool reference = model::referenceKey(component->kind, member.first) != nullptr;
            if (reference && member.second.isString()) {
                if (const Component* target = m_game->find(member.second.text())) {
                    text = componentLabel(*target);
                }
            }
            auto* value = new QTableWidgetItem(text);
            value->setData(kKeyRole, fromUtf8(member.first));
            if (!member.second.isScalar() || reference) {
                value->setFlags(value->flags() & ~Qt::ItemIsEditable);
            }
            m_fields->setItem(row, 0, key);
            m_fields->setItem(row, 1, value);
        }
    }
    m_fields->resizeColumnToContents(0);
    m_filling = false;
}

void MainWindow::fieldEdited(QTableWidgetItem* item)
{
    if (m_filling || !m_game || item->column() != 1) {
        return;
    }
    Component* component = m_game->find(m_shownId);
    const std::string key = toUtf8(item->data(kKeyRole).toString());
    Value* field = component ? component->fields.find(key) : nullptr;
    if (!field || !field->isScalar()) {
        return;
    }
    const std::string text = toUtf8(item->text());
    if (text == field->text()) {
        return;
    }
    // A number stays a number and a string a string; what the field was decides.
    *field = field->isString() ? Value::string(text) : Value::plain(text);
    setModified(true);
    // The label in the tree may show what changed.
    if (QTreeWidgetItem* current = m_tree->currentItem()) {
        current->setText(0, component->kind == ComponentKind::Game ? fromUtf8(m_game->title())
                                                                   : componentLabel(*component));
    }
    updateStatus();
}

void MainWindow::setModified(bool modified)
{
    m_modified = modified;
    updateTitle();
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
    setWindowModified(m_modified);
}

void MainWindow::updateStatus()
{
    if (!m_game) {
        return;
    }
    const runtime::RuntimePart part = runtime::generateRuntimePart(*m_game);
    if (part.issues.empty()) {
        statusBar()->showMessage(tr("The game folder is complete."));
    } else {
        statusBar()->showMessage(
            tr("%n issue(s): %1", nullptr, static_cast<int>(part.issues.size()))
                .arg(fromUtf8(part.issues.front())));
    }
}

bool MainWindow::maySwitchAway()
{
    if (!m_game || !m_modified) {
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
    if (maySwitchAway()) {
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::showMessages(const QString& title, const std::vector<std::string>& messages)
{
    QStringList lines;
    for (const std::string& message : messages) {
        lines << fromUtf8(message);
    }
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
    const QString user = qEnvironmentVariable("USER", qEnvironmentVariable("USERNAME"));
    return user;
}

} // namespace ppucconfig::app
