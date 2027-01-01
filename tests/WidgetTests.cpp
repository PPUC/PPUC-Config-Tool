// The window, headless (QT_QPA_PLATFORM=offscreen): it opens a game, edits fields through the
// form, shows the issues, adds and deletes components, undoes, and saves what it edited.

#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QApplication>
#include <QPlainTextEdit>
#include <QMenuBar>
#include <QTranslator>
#include <QTextBrowser>
#include <QTextDocument>
#include <QAction>
#include <QPainter>
#include <QBuffer>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTabWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QTemporaryDir>
#include <QPdfWriter>
#include <QImage>
#include <QTimer>
#include <QToolTip>
#include <QElapsedTimer>
#include <QMenu>
#include <QToolBar>
#include <QDialog>
#include <QCompleter>
#include <QKeyEvent>
#include <QCheckBox>
#include <QGroupBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QSplitter>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>
#include <QSpinBox>
#include <QTreeWidget>

#include <algorithm>
#include <memory>
#include <cmath>
#include <filesystem>
#include <set>

#include "AddressSwitchView.h"
#include "BoardPicture.h"
#include "Appearance.h"
#include "ColorEdit.h"
#include "ComponentEditor.h"
#include "LuaEditor.h"
#include "LuaLanguageServer.h"
#include "SimulatorSession.h"
#include "CollaborationWindow.h"
#include "RulesPlayfieldWindow.h"
#include "model/Lamps.h"
#include "VirtualMachineWindow.h"
#include "WiringDiagramWindow.h"
#include "MainWindow.h"
#include "HandbookWindow.h"
#include "ProjectDocument.h"
#include "AssetBrowser.h"
#include "SourcesPage.h"
#include "LedEffectPreview.h"
#include "TableEditor.h"
#include "model/IniTiers.h"
#include "ZoomPicture.h"
#include "model/Sources.h"
#include "runtime/GameFolderImport.h"
#include "runtime/Handbooks.h"
#include "runtime/Library.h"
#include "MediaPage.h"
#include "PackEditor.h"
#include "PlayfieldPage.h"
#include "model/BoardHardware.h"
#include "VpxTableImport.h"
#include "Run.h"
#include "PupConvertDialog.h"
#include "SettingsDialog.h"
#include "SlideEditor.h"
#include "Translations.h"
#include "TableEditor.h"
#include "WheelGuard.h"
#include "WizardDialog.h"
#include "wizard/PlayfieldDiagram.h"
#include "TestSupport.h"
#include "edit/History.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "project/KitAddons.h"
#include "BlocklyEditor.h"
#include "BlocklyLua.h"
#include "BlocklyPage.h"
#include "BlocklyRules.h"
#include "ScoreboardPage.h"
#include "runtime/Scoreboard.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "project/ProjectFile.h"
#include "validate/Validation.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

std::string idOf(const model::Game& game, ComponentKind kind, int64_t number)
{
    for (const Component* component : game.ofKind(kind)) {
        if (model::intField(component->fields, "number") == number) {
            return component->id;
        }
    }
    test::fail("no " + std::string(model::kindName(kind)) + " " + std::to_string(number));
}

int64_t fieldOf(const model::Game& game, const std::string& id, const char* key)
{
    return model::intField(game.find(id)->fields, key, -1);
}

// Lets the window finish what it scheduled (the form is rebuilt after the event).
void settle()
{
    QApplication::processEvents();
    QApplication::processEvents();
}

template <typename Widget>
Widget* field(app::MainWindow& window, const char* key)
{
    auto* widget = qobject_cast<Widget*>(window.editor()->fieldWidget(QString::fromLatin1(key)));
    expect(widget != nullptr, std::string("the form has a field ") + key);
    return widget;
}

bool issueListed(app::MainWindow& window, const QString& text)
{
    for (int i = 0; i < window.issueList()->count(); ++i) {
        if (window.issueList()->item(i)->text().contains(text)) {
            return true;
        }
    }
    return false;
}

void testEditThroughTheForm()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    QTreeWidgetItem* root = window.tree()->topLevelItem(0);
    expect(root && root->childCount() == 3 && root->child(0)->text(0) == QLatin1String("Machine") &&
               root->child(1)->text(0) == QLatin1String("Variants") &&
               root->child(2)->text(0) == QLatin1String("Library"),
           "the machine, the variants and the library under the game");
    auto lastChild = [](QTreeWidgetItem* item) {
        return item->childCount() ? item->child(item->childCount() - 1) : nullptr;
    };
    QTreeWidgetItem* machineSummaries = lastChild(root->child(0));
    QTreeWidgetItem* variantSummaries = lastChild(root->child(1));
    auto lists = [](QTreeWidgetItem* summaries, const QString& prefix) {
        for (int i = 0; summaries && i < summaries->childCount(); ++i) {
            if (summaries->child(i)->text(0).startsWith(prefix)) {
                return true;
            }
        }
        return false;
    };
    expect(machineSummaries && machineSummaries->text(0) == QLatin1String("Summaries") &&
               lists(machineSummaries, QStringLiteral("Switches (")) &&
               !lists(machineSummaries, QStringLiteral("Rules (")),
           "the machine's summaries under the machine");
    expect(variantSummaries && variantSummaries->text(0) == QLatin1String("Summaries") &&
               lists(variantSummaries, QStringLiteral("Rules (")),
           "the rules' summary under the variants");
    // The original ROM's rule is an effect, under its variant.
    QTreeWidgetItem* variantNode = root->child(1)->child(0);
    QTreeWidgetItem* effects = nullptr;
    for (int i = 0; variantNode && i < variantNode->childCount(); ++i) {
        if (variantNode->child(i)->text(0) == QLatin1String("Effects")) {
            effects = variantNode->child(i);
        }
    }
    expect(effects && effects->childCount() == 1 &&
               effects->child(0)->text(0).contains(QLatin1String("attract")),
           "the rule is under the variant's effects");
    QTreeWidgetItem* machine = root->child(0);
    // The boards first, under Boards; then the machine's pages, then its summaries.
    QTreeWidgetItem* boardsNode = machine->child(0);
    int boards = 0;
    for (int i = 0; boardsNode && i < boardsNode->childCount(); ++i) {
        const QString id = boardsNode->child(i)->data(0, Qt::UserRole).toString();
        const model::Component* component = window.game()->find(id.toStdString());
        boards += component && component->kind == ComponentKind::Board ? 1 : 0;
    }
    expect(boardsNode && boardsNode->text(0) == QLatin1String("Boards") && boards == 3 &&
               boardsNode->childCount() == 3 &&
               machine->child(1)->text(0) == QLatin1String("Displays") &&
               machine->childCount() == static_cast<int>(model::gamePages().size()) + 2,
           "the machine's pages, its three boards and its summaries");
    // Boards shows the boards as a table.
    window.tree()->setCurrentItem(boardsNode);
    settle();
    expect(window.tableEditor()->isVisibleTo(&window), "Boards shows the boards as a table");
    expect(window.issueList()->count() == 0, "the minimal game has no issues");
    // An imported folder has no project file yet: it counts as not saved.
    const bool importedUnsaved = window.isModified();
    expect(importedUnsaved, "an imported game folder is not saved yet");

    const model::Game& game = *window.game();
    const std::string flipper = idOf(game, ComponentKind::Output, 45);
    window.selectComponent(flipper);
    settle();
    expect(window.editor()->shownId() == flipper, "the form shows the selected output");
    expect(field<QComboBox>(window, "fastFlipSwitch")->currentText().startsWith("Switch 112"),
           "a reference shows the switch it names");
    expect(field<QComboBox>(window, "port")->currentText() == QLatin1String("17"),
           "the port shows the connector number, as config-tool does");

    // Power as a percentage, written as a byte.
    auto* power = field<QSpinBox>(window, "power");
    expect(power->suffix() == QLatin1String(" %") && power->maximum() == 100 &&
               power->value() == model::byteToPercent(fieldOf(*window.game(), flipper, "power")),
           "power is shown in percent");
    power->setValue(50);
    expect(fieldOf(*window.game(), flipper, "power") == 128, "50 % is written as 128");
    window.undo();
    settle();

    auto* maxPulse = field<QSpinBox>(window, "maxPulseTime");
    maxPulse->setValue(35);
    expect(fieldOf(*window.game(), flipper, "maxPulseTime") == 35, "the edit reaches the game");
    expect(window.isModified(), "the game is modified");
    maxPulse->setValue(0);
    settle();
    expect(issueListed(window, "flipper power winding"),
           "a flipper power winding without a bound is listed as an issue");
    window.undo();
    settle();
    expect(fieldOf(*window.game(), flipper, "maxPulseTime") == 40,
           "the edits of one field are one undo step");
    expect(window.isModified() == importedUnsaved, "and the game is as it was opened");
    expect(window.issueList()->count() == 0, "the issue is gone with it");
    window.redo();
    window.undo();
    settle();

    // A flag, unset by unchecking.
    auto* ballSearch = field<QCheckBox>(window, "ballSearch");
    ballSearch->setChecked(true);
    expect(window.game()->find(flipper)->fields.find("ballSearch") != nullptr, "a flag is set");
    ballSearch->setChecked(false);
    expect(window.game()->find(flipper)->fields.find("ballSearch") == nullptr,
           "and removed again, as config-tool writes flags");
}

void testAddMoveDelete()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string cabinet = idOf(*window.game(), ComponentKind::Board, 1);
    const std::string playfield = idOf(*window.game(), ComponentKind::Board, 2);

    const std::string added = window.addComponent(ComponentKind::Switch, cabinet);
    settle();
    expect(!added.empty() && window.editor()->shownId() == added,
           "a new switch is selected and shown");
    expect(window.issueList()->count() == 0, "a new switch is valid");

    // Moving it to another board: the form offers that board's connectors.
    auto* board = field<QComboBox>(window, "board");
    board->setCurrentIndex(board->findData(QString::fromStdString(playfield)));
    settle();
    expect(window.game()->find(added)->fields.find("board")->text() == playfield,
           "the switch is on the playfield board");
    // Its port (GPIO 5) is free there too: no issue, and the form was rebuilt for the board.
    expect(window.issueList()->count() == 0, "still valid on the other board");
    expect(field<QComboBox>(window, "port")->count() == 16,
           "the form offers the sixteen inputs of the playfield board");

    expect(window.deleteComponent(playfield, false), "the playfield board is deleted");
    settle();
    expect(window.game()->find(added) == nullptr &&
               window.game()->find(idOf(*window.game(), ComponentKind::Board, 1)) != nullptr,
           "with what was on it");
    window.undo();
    settle();
    expect(window.game()->find(added) != nullptr, "undo brings it all back");
}

void testSaveAndReopen()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string knocker = idOf(*window.game(), ComponentKind::Output, 7);
    window.selectComponent(knocker);
    settle();
    field<QSpinBox>(window, "maxPulseTime")->setValue(25);

    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-window.png").string()));

    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "edited.ppuc";
    expect(window.saveTo(file) && !window.isModified(), "the window saves");
    project::OpenResult opened = project::openProject(file);
    expect(opened.game.has_value(), "what it saved opens");
    expect(fieldOf(*opened.game, knocker, "maxPulseTime") == 25 &&
               !opened.game->find(knocker)->fields.find("maxPulseTime")->isString(),
           "the edit was saved, and maxPulseTime is still a number");
}

void testSettingsPages()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string gameId = window.game()->game().id;

    // The import's one variant holds the game's settings (runtime/Variants.h).
    const std::vector<const model::Component*> variants = runtime::variants(*window.game());
    expect(variants.size() == 1, "an imported game folder is one variant");
    const std::string variantId = variants.front()->id;

    // In the tree: "Variants" with the variant, its pages under it.
    QTreeWidgetItem* variantItem = nullptr;
    QTreeWidgetItemIterator it(window.tree());
    while (*it) {
        if ((*it)->data(0, Qt::UserRole).toString() == QString::fromStdString(variantId) &&
            !(*it)->data(0, Qt::UserRole + 2).isValid() &&
            !(*it)->data(0, Qt::UserRole + 1).isValid()) {
            variantItem = *it;
        }
        ++it;
    }
    expect(variantItem && variantItem->parent() &&
               variantItem->parent()->text(0) == QLatin1String("Variants") &&
               variantItem->childCount() ==
                   static_cast<int>(model::shownVariantPages(
                                        "pinmame", window.game()->find(variantId)->fields, false)
                                        .size()) +
                       1,
           "the variant is under Variants, with its pages");
    std::vector<QString> pageTitles;
    for (int i = 0; i < variantItem->childCount(); ++i) {
        pageTitles.push_back(variantItem->child(i)->text(0));
    }
    expect(std::find(pageTitles.begin(), pageTitles.end(), QStringLiteral("Tilt")) !=
                   pageTitles.end() &&
               std::find(pageTitles.begin(), pageTitles.end(),
                         QStringLiteral("Switch Groups")) == pageTitles.end(),
           "an original ROM's expert pages only when they have something set: the fixture's "
           "tilt, not its empty switch groups");
    window.selectComponent(variantId);
    settle();
    expect(window.editor()->shownId() == variantId &&
               field<QComboBox>(window, "ini.Game.Engine")->currentText().contains("pinmame"),
           "the variant's form has its engine");

    // Tilt: the switches game.yaml names, as references; a value not set is ppuc's default.
    window.selectPage("tilt");
    settle();
    expect(window.editor()->shownId() == variantId && window.editor()->shownPage() == "tilt",
           "the variant's tilt page is shown");
    auto* tiltSwitches = field<QListWidget>(window, "gameYaml.tilt.switches");
    int checked = 0;
    for (int i = 0; i < tiltSwitches->count(); ++i) {
        checked += tiltSwitches->item(i)->checkState() == Qt::Checked ? 1 : 0;
    }
    expect(checked == 1, "the one tilt switch of the fixture is checked");
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-tilt.png").string()));
    auto* warnings = field<QSpinBox>(window, "gameYaml.tilt.warnings");
    warnings->setValue(3);
    expect(test::settingAt(*window.game(), "gameYaml.tilt.warnings")->text() == "3",
           "a game.yaml value is set");

    // ppuc.ini, on its pages by task: a flag from the file, and a value set and cleared again.
    window.selectPage("operation");
    settle();
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-ini.png").string()));
    auto* ballSearch = field<QComboBox>(window, "ini.Runtime.BallSearch");
    expect(ballSearch->currentText() == "false", "the fixture's BallSearch=false is shown");
    ballSearch->setCurrentIndex(ballSearch->findData(QStringLiteral("true")));
    expect(test::settingAt(*window.game(), "ini.Runtime.BallSearch")->text() ==
               "true",
           "a flag is set");
    window.selectPage("sound");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    // The music's gap under Audio with the levels: no box named after the file's [Paths].
    auto* gap = window.editor()->fieldWidget("ini.Paths.MusicGapMs");
    expect(gap && gap->parentWidget() ==
                      window.editor()->fieldWidget("ini.Audio.Volume")->parentWidget(),
           "the music's gap is among the audio levels");
    auto* volume = field<QLineEdit>(window, "ini.Audio.Volume");
    expect(volume->text().isEmpty() && volume->placeholderText().contains("100"),
           "a key the file does not set shows the reference's example");
    volume->setText(QStringLiteral("80"));
    Q_EMIT volume->textEdited(QStringLiteral("80"));
    expect(test::settingAt(*window.game(), "ini.Audio.Volume")->text() == "80",
           "a value is set");
    volume->setText(QString());
    Q_EMIT volume->textEdited(QString());
    expect(test::settingAt(*window.game(), "ini.Audio.Volume") == nullptr,
           "and an emptied one is not written");

    // Switch groups, an original ROM's expert page: there with Show all settings. A new group
    // is written once it has switches.
    window.selectPage("switchGroups");
    settle();
    expect(window.editor()->shownPage() == "sound", "no switch groups page without it");
    auto* showAllPages = window.editor()->findChild<QCheckBox*>(QStringLiteral("allSettings"));
    expect(showAllPages != nullptr, "the sound page has Show all settings");
    showAllPages->setChecked(true);
    settle();
    window.selectPage("switchGroups");
    settle();
    auto* table = qobject_cast<QTableWidget*>(window.editor()->fieldWidget("switchGroups"));
    expect(table && table->rowCount() == 0, "the fixture has no switch groups");
    QPushButton* add = nullptr;
    for (QPushButton* button : window.editor()->findChildren<QPushButton*>()) {
        if (button->text() == "Add Group") {
            add = button;
        }
    }
    expect(add != nullptr, "the page can add a group");
    add->click();
    expect(test::settingAt(*window.game(), "ioBoards.switchGroups") == nullptr,
           "a group without switches is not written");
    table->item(0, 0)->setText(QStringLiteral("lanes"));
    table->item(0, 1)->setText(QStringLiteral("13, 22"));
    const value::Value* lanes =
        test::settingAt(*window.game(), "ioBoards.switchGroups.lanes.switches");
    expect(lanes && lanes->items().size() == 2, "the group with its switches is written");

    window.undo();
    window.undo();
    settle();
    expect(test::settingAt(*window.game(), "ioBoards.switchGroups") == nullptr,
           "and undone");
    QSettings().remove(QStringLiteral("editor/allSettings"));
}

// Types into a widget, key by key; '\n' is Return.
void type(QWidget* widget, const QString& text)
{
    for (const QChar c : text) {
        const bool newline = c == QLatin1Char('\n');
        const int key = newline ? int(Qt::Key_Return) : int(c.toUpper().unicode());
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier,
                        newline ? QStringLiteral("\r") : QString(c));
        QApplication::sendEvent(widget, &press);
    }
    settle();
}

std::string luaOf(const model::Game& game, const std::string& id)
{
    const Component* rule = game.find(id);
    const auto lua = rule->attachments.find("lua");
    return lua == rule->attachments.end() ? std::string() : lua->second;
}

void testRuleEditor()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const std::vector<const Component*> rules = window.game()->ofKind(ComponentKind::Rule);
    expect(rules.size() == 1, "the minimal game has one rule");
    const std::string id = rules.front()->id;
    window.selectComponent(id);
    settle();
    app::LuaEditor* lua = window.editor()->luaEditor();
    expect(lua != nullptr, "a rule is edited in the rules editor");
    app::LuaTextEdit* text = lua->textEdit();
    expect(text->toPlainText().contains(QLatin1String("function ppuc.onSwitchChanged")),
           "the editor shows the rule's Lua");
    expect(!text->document()->findBlockByNumber(1).layout()->formats().isEmpty(),
           "the Lua is highlighted");

    // A handler from the menu: appended, with the cursor in its body.
    lua->insertHandler(QStringLiteral("ppuc.onBallChanged"));
    settle();
    expect(luaOf(*window.game(), id).find("function ppuc.onBallChanged(ball)\n  \nend\n") !=
               std::string::npos,
           "the handler's skeleton reaches the game");
    const int body = text->textCursor().blockNumber() + 1;
    expect(text->document()->findBlockByNumber(body - 2).text().startsWith(
               QLatin1String("function ppuc.onBallChanged")),
           "the cursor is in the handler's body");

    // Completion: ppuc's functions as the name is typed, inserted with the parenthesis.
    type(text, QStringLiteral("ppuc.pulseC"));
    QCompleter* completer = text->completer();
    expect(completer->popup()->isVisible(), "typing ppuc. opens the completion");
    expect(completer->completionCount() == 1, "ppuc.pulseC is ppuc.pulseCoil only");
    Q_EMIT completer->activated(completer->completionModel()->index(0, 0));
    settle();
    expect(text->textCursor().block().text() == QLatin1String("  ppuc.pulseCoil("),
           "the completion inserts the function and its parenthesis, not " +
               text->textCursor().block().text().toStdString());
    expect(lua->hint()->text().contains(QLatin1String("number, durationMs")),
           "the hint says what the function takes");
    type(text, QStringLiteral("98, 20)"));
    expect(issueListed(window, QStringLiteral("ppuc.pulseCoil(98): the game has no coil 98")),
           "a coil the game does not have is a warning");
    expect(text->marks().count(body) == 1 && !text->marks().at(body),
           "the line is marked as a warning");

    // The game's devices by name, inserting the number.
    completer->setCompletionPrefix(QStringLiteral("coin door"));
    expect(completer->completionCount() == 1 &&
               completer->completionModel()->index(0, 0).data(Qt::UserRole + 2).toString() ==
                   QLatin1String("22"),
           "switch 22 by its name");

    // A syntax error is an error at its line, and the issue list goes there.
    QTextCursor end = text->textCursor();
    end.movePosition(QTextCursor::End);
    text->setTextCursor(end);
    type(text, QStringLiteral("if x then"));
    const int last = text->document()->blockCount();
    expect(text->marks().count(last) == 1 && text->marks().at(last),
           "the unfinished if is an error on the last line");
    expect(lua->hint()->text().startsWith(QLatin1String("Error: line")),
           "the hint shows the error of the cursor's line");
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-rule.png").string()));
    text->setTextCursor(QTextCursor(text->document()));
    for (int i = 0; i < window.issueList()->count(); ++i) {
        QListWidgetItem* item = window.issueList()->item(i);
        if (item->text().contains(QLatin1String("expected"))) {
            Q_EMIT window.issueList()->itemActivated(item);
        }
    }
    settle();
    expect(window.editor()->luaEditor()->textEdit()->textCursor().blockNumber() + 1 == last,
           "activating the issue goes to its line");

    // Undo takes the typing back.
    for (int i = 0; i < 100 && luaOf(*window.game(), id).find("if x") != std::string::npos; ++i) {
        window.undo();
    }
    settle();
    expect(luaOf(*window.game(), id).find("if x then") == std::string::npos, "undone");
}

void testOpenDownload()
{
    const auto unpackFolders = [] {
        std::set<std::filesystem::path> folders;
        for (const auto& entry :
             std::filesystem::directory_iterator(std::filesystem::temp_directory_path())) {
            if (entry.path().filename().string().rfind("ppuc-config-archive-", 0) == 0) {
                folders.insert(entry.path());
            }
        }
        return folders;
    };
    const std::set<std::filesystem::path> before = unpackFolders();
    std::filesystem::path unpackedFolder;
    {
        app::MainWindow window;
        const std::filesystem::path download =
            std::filesystem::path(PPUC_CONFIG_DOWNLOADS_DIR) / "minimal-gnutar.tar.gz";
        expect(window.openPath(QString::fromStdString(download.string())),
               "the window opens config-tool's game folder download");
        settle();
        expect(window.game() && window.game()->ofKind(ComponentKind::Rule).size() == 1,
               "the download's game is shown");
        expect(window.isModified(), "a download is not saved yet");
        // Its assets are read from where it was unpacked, so that stays while the window is
        // open: a project saved now carries them.
        test::TemporaryFolder folder;
        expect(window.saveTo(folder.path() / "download.ppuc"), "the download saves as a project");
        const project::OpenResult reopened = project::openProject(folder.path() / "download.ppuc");
        expect(reopened.game && reopened.game->assets().size() == window.game()->assets().size(),
               "with its assets");
        for (const std::filesystem::path& folder : unpackFolders()) {
            if (!before.count(folder)) {
                unpackedFolder = folder;
            }
        }
        expect(!unpackedFolder.empty(), "the download is unpacked into a temporary folder");
    }
    expect(!std::filesystem::exists(unpackedFolder), "which goes with the window");
}

std::vector<std::string> idsOf(const model::Game& game, ComponentKind kind,
                               std::initializer_list<int64_t> numbers)
{
    std::vector<std::string> ids;
    for (const int64_t number : numbers) {
        ids.push_back(idOf(game, kind, number));
    }
    return ids;
}

int rowOf(app::TableEditor& table, const std::string& id)
{
    for (int row = 0; row < table.table()->rowCount(); ++row) {
        if (table.table()->item(row, 0)->data(Qt::UserRole + 1).toString().toStdString() == id) {
            return row;
        }
    }
    test::fail("no row for " + id);
}

void testTables()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    window.selectTable(ComponentKind::Switch);
    settle();
    app::TableEditor& table = *window.tableEditor();
    expect(table.isVisibleTo(&window) && table.kind() == ComponentKind::Switch, "the switches' table");
    expect(table.table()->rowCount() == 5, "five switches");

    // A cell set in a selected row is set in all selected rows, as one step.
    const std::vector<std::string> three =
        idsOf(*window.game(), ComponentKind::Switch, {22, 13, 111});
    table.selectIds(three);
    const int debounce = table.columnOf("debounce");
    expect(debounce >= 0, "a debounce column");
    table.setField(rowOf(table, three[0]), debounce, Value::integer(7));
    settle();
    for (const std::string& id : three) {
        expect(fieldOf(*window.game(), id, "debounce") == 7, "debounce of the three");
    }
    expect(fieldOf(*window.game(), idOf(*window.game(), ComponentKind::Switch, 112), "debounce") == 2,
           "not of the others");
    expect(table.selectedIds().size() == 3, "the selection stays after the edit");
    window.undo();
    settle();
    expect(fieldOf(*window.game(), three[1], "debounce") == 10, "one undo for all three");

    // The cell's editor is the form's widget; its value is set when it is done.
    {
        table.selectIds({three[2]});
        const QModelIndex index =
            table.table()->model()->index(rowOf(table, three[2]), debounce);
        QAbstractItemDelegate* delegate = table.table()->itemDelegate();
        QWidget* editor =
            delegate->createEditor(table.table()->viewport(), QStyleOptionViewItem(), index);
        auto* spin = qobject_cast<QSpinBox*>(editor);
        expect(spin && spin->value() == 2, "a spin box with the switch's debounce");
        spin->setValue(9);
        expect(fieldOf(*window.game(), three[2], "debounce") == 2, "not set while editing");
        delegate->setModelData(editor, table.table()->model(), index);
        delete editor;
        settle();
        expect(fieldOf(*window.game(), three[2], "debounce") == 9, "set when done");
        window.undo();
        settle();
    }

    // The dialog sets what it shows in all selected rows.
    table.selectIds(three);
    QTimer::singleShot(0, [&] {
        auto* dialog = table.findChild<QDialog*>(QStringLiteral("setFieldDialog"));
        expect(dialog != nullptr, "the dialog opens");
        auto* box = dialog->findChild<QSpinBox*>(QStringLiteral("value"));
        expect(box && box->value() == 10, "it starts from the first selected row");
        box->setValue(5);
        dialog->accept();
    });
    table.setFieldOfSelected(debounce);
    settle();
    for (const std::string& id : three) {
        expect(fieldOf(*window.game(), id, "debounce") == 5, "the dialog's debounce in all three");
    }

    // A check box of a selected row: all selected rows.
    const int button = table.columnOf("button");
    table.selectIds(three);
    QTableWidgetItem* check = table.table()->item(rowOf(table, three[0]), button);
    check->setCheckState(check->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
    settle();
    const bool coinButton = window.game()->find(three[0])->fields.find("button") != nullptr;
    expect(coinButton && window.game()->find(three[2])->fields.find("button"),
           "the button flag of all three");

    // Copies, selected afterwards; deleted together, one undo step.
    const std::vector<std::string> copies = window.duplicateComponents({three[0], three[1]});
    settle();
    expect(copies.size() == 2 && table.table()->rowCount() == 7, "two copies in the table");
    expect(table.selectedIds().size() == 2, "the copies are selected");
    expect(window.deleteComponents(copies, false), "the copies are deleted");
    settle();
    expect(table.table()->rowCount() == 5, "five again");
    window.undo();
    settle();
    expect(table.table()->rowCount() == 7, "and back with one undo");

    // Renumbering the selected rows in the table's order.
    table.selectIds(copies);
    window.applyEdit(edit::renumber(*window.game(), table.selectedIds(), 60));
    settle();
    expect(fieldOf(*window.game(), copies[0], "number") == 60 &&
               fieldOf(*window.game(), copies[1], "number") == 61,
           "renumbered");

    // Colors: in the LEDs' table, in the form, in the tree, in the picker's offers.
    window.selectTable(ComponentKind::Led);
    settle();
    expect(table.kind() == ComponentKind::Led && table.table()->rowCount() >= 1, "the LEDs");
    expect(app::ColorEdit::gameColors().contains(QStringLiteral("FFFFFF")),
           "the picker offers the game's white");
    const std::string led = window.game()->ofKind(ComponentKind::Led).front()->id;
    table.setField(rowOf(table, led), table.columnOf("color"), Value::string("FF0000"));
    settle();
    expect(model::textField(window.game()->find(led)->fields, "color") == "FF0000",
           "a color set in the table");
    window.selectComponent(led);
    settle();
    auto* color = field<app::ColorEdit>(window, "color");
    expect(color->color() == QLatin1String("FF0000"), "the form shows it");
    auto* text = color->findChild<QLineEdit*>(QStringLiteral("colorText"));
    text->setText(QStringLiteral("00FF0"));
    Q_EMIT text->textEdited(QStringLiteral("00FF0"));
    settle();
    expect(model::textField(window.game()->find(led)->fields, "color") == "FF0000",
           "half a color is not set");
    text->setText(QStringLiteral("00ff00"));
    Q_EMIT text->textEdited(QStringLiteral("00ff00"));
    settle();
    expect(model::textField(window.game()->find(led)->fields, "color") == "00FF00",
           "a typed color is set, upper case");
    expect(app::ColorEdit::toText(QColor(Qt::blue), QStringLiteral("80FF0000")) ==
               QLatin1String("800000FF"),
           "a picked color keeps the white channel");
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-led.png").string()));
    window.selectTable(ComponentKind::Switch);
    settle();
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-table.png").string()));
}

bool hasAsset(const model::Game& game, const std::string& path)
{
    return std::any_of(game.assets().begin(), game.assets().end(),
                       [&](const model::Asset& asset) { return asset.path == path; });
}

// Whether the default variant's game folder has the file (runtime::resolveVariant()).
bool inGameFolder(const model::Game& game, const std::string& path)
{
    return hasAsset(runtime::resolveDefault(game), path);
}

void testMedia()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const model::Component* variant = runtime::defaultVariant(*window.game());
    expect(variant != nullptr, "the minimal game has a variant");
    const std::string variantId = variant->id;
    const std::string own = runtime::variantFilesPrefix(variantId);
    // The game's files are on its variant's page.
    window.selectPage("media", variantId);
    settle();
    expect(window.editor()->shownId() == variantId, "the variant's media page");
    // The page shown now: the form hides the one it replaced and deletes it later.
    auto page = [&window] {
        app::MediaPage* found = nullptr;
        for (app::MediaPage* candidate : window.editor()->findChildren<app::MediaPage*>()) {
            if (!candidate->isHidden() && !candidate->parentWidget()->isHidden()) {
                found = candidate;
            }
        }
        expect(found != nullptr, "the media page");
        return found;
    };
    // The fixture's translite-on.png, a shared file of the machine, is a placeholder, not an
    // image.
    expect(page()->translitePreview(false)->text().contains(QLatin1String("translite-on.png")),
           "the machine's shared translite is named where it cannot be previewed");
    expect(page()->translitePreview(true)->pixmap().isNull(), "no attract translite yet");

    test::TemporaryFolder folder;
    const std::filesystem::path png = folder.path() / "attract.png";
    QImage image(64, 32, QImage::Format_RGB32);
    image.fill(Qt::red);
    expect(image.save(QString::fromStdString(png.string())), "an image to choose");
    const std::filesystem::path jpg = folder.path() / "game.jpg";
    expect(image.save(QString::fromStdString(jpg.string())), "and another");

    expect(page()->setTranslite(true, png), "the attract translite is set");
    settle();
    expect(hasAsset(*window.game(), own + "translite-off.png"),
           "as the variant's own translite-off.png");
    expect(!page()->translitePreview(true)->pixmap().isNull(), "with its preview");
    expect(page()->setTranslite(false, jpg), "the game's translite is replaced");
    settle();
    expect(inGameFolder(*window.game(), "translite-on.jpg") &&
               !inGameFolder(*window.game(), "translite-on.png"),
           "by translite-on.jpg; the shared .png ppuc would take instead is left out");
    expect(hasAsset(*window.game(), "translite-on.png"), "the machine keeps its shared file");
    window.undo();
    settle();
    expect(inGameFolder(*window.game(), "translite-on.png") &&
               !inGameFolder(*window.game(), "translite-on.jpg"),
           "one undo brings the .png back");

    // A shared file left out of the variant, and taken again.
    page()->removeFiles({"translite-on.png"});
    settle();
    expect(!inGameFolder(*window.game(), "translite-on.png") &&
               hasAsset(*window.game(), "translite-on.png"),
           "a shared file is left out of the variant, not removed from the machine");
    expect(page()->leftOutList()->count() == 1 &&
               page()->leftOutList()->item(0)->text() == QLatin1String("translite-on.png"),
           "and listed as left out");
    page()->takeAgain({"translite-on.png"});
    settle();
    expect(inGameFolder(*window.game(), "translite-on.png") &&
               !window.game()->find(variantId)->fields.find(runtime::kExcludeFiles),
           "taken again");

    // Music: files, titles, credits; the variant's.
    const std::filesystem::path theme = folder.path() / "a theme.ogg";
    const std::filesystem::path bee = folder.path() / "b.mp3";
    expect(io::writeTextFile(theme, "ogg") && io::writeTextFile(bee, "mp3"), "two tracks");
    expect(page()->addMusic({theme, bee}), "music is added");
    settle();
    expect(hasAsset(*window.game(), own + "music/a theme.ogg") &&
               hasAsset(*window.game(), own + "music/b.mp3"),
           "into the variant's music/");
    expect(page()->musicTable()->rowCount() == 2 &&
               page()->musicTable()->item(0, 0)->text() == QLatin1String("a theme"),
           "titled after their files");
    page()->setMusicTitle("b.mp3", QStringLiteral("Bee"));
    page()->setMusicAttribution("b.mp3", QStringLiteral("Music by someone\nSource: somewhere"));
    settle();
    const Value* music = window.game()->find(variantId)->fields.find(runtime::kGameMusic);
    expect(music && music->items().size() == 2 &&
               model::textField(music->items()[1], "title") == "Bee" &&
               model::textField(music->items()[1], "attribution") ==
                   "Music by someone\nSource: somewhere",
           "title and credit of b.mp3, on the variant");
    expect(!window.game()->game().fields.find(runtime::kGameMusic), "not on the machine");
    page()->removeMusic({"a theme.ogg"});
    settle();
    expect(!hasAsset(*window.game(), own + "music/a theme.ogg") &&
               window.game()->find(variantId)->fields.find(runtime::kGameMusic)->items().size() ==
                   1,
           "a track goes with its title");

    // Other files.
    const std::filesystem::path pal = folder.path() / "minimal.cRZ";
    expect(io::writeTextFile(pal, "serum"), "a colorization");
    expect(page()->addFile(pal, "pinmame/altcolor/minimal/minimal.cRZ"), "it is added");
    settle();
    expect(page()->packList()->count() == 1 &&
               page()->packList()->item(0)->text().contains(QLatin1String("Colorization")),
           "and listed as the colorization pack");
    expect(!page()->addFile(pal, "../outside.cRZ") && !page()->addFile(pal, "io-boards.yaml"),
           "not outside the game folder, nor over a generated file");
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-media.png").string()));

    // A sound pack from a zip, listed apart from the other files, replaced and removed.
    {
        io::ZipWriter zip(folder.path() / "sounds.zip");
        expect(zip.add("Minimal Sounds/altsound.csv", "csv") &&
                   zip.add("Minimal Sounds/a.ogg", "ogg") && zip.finish(),
               "a pack");
    }
    expect(page()->addPack(runtime::PackKind::AltSound, folder.path() / "sounds.zip"),
           "the pack is added");
    settle();
    expect(hasAsset(*window.game(), own + "pinmame/altsound/minimal/a.ogg"),
           "into pinmame/altsound/minimal/, unwrapped");
    expect(page()->packList()->count() == 2 &&
               page()->fileList()->findItems(QStringLiteral("altsound"), Qt::MatchContains).isEmpty(),
           "listed as a pack, not as files");
    page()->removePack("pinmame/altsound/minimal/");
    settle();
    expect(!hasAsset(*window.game(), own + "pinmame/altsound/minimal/a.ogg"), "removed");
    window.undo();
    settle();
    expect(hasAsset(*window.game(), own + "pinmame/altsound/minimal/altsound.csv"), "and back");

    // The machine's page: its shared files, the translite among them.
    window.selectPage("media", window.game()->game().id);
    settle();
    expect(window.editor()->shownId() == window.game()->game().id &&
               !page()->fileList()
                    ->findItems(QStringLiteral("translite-on.png"), Qt::MatchExactly)
                    .isEmpty() &&
               page()->musicTable() == nullptr,
           "the machine's page lists its shared files and has no music of a game");

    // Saved and opened again: all of it is in the project.
    expect(window.saveTo(folder.path() / "media.ppuc"), "saved");
    const project::OpenResult reopened = project::openProject(folder.path() / "media.ppuc");
    expect(reopened.game.has_value(), "reopened");
    expect(hasAsset(*reopened.game, own + "pinmame/altsound/minimal/a.ogg"),
           "with the pack's files");
    expect(hasAsset(*reopened.game, own + "translite-off.png") &&
               hasAsset(*reopened.game, own + "music/b.mp3") &&
               hasAsset(*reopened.game, own + "pinmame/altcolor/minimal/minimal.cRZ"),
           "with its files");
    const Value* saved = reopened.game->find(variantId)->fields.find(runtime::kGameMusic);
    expect(saved && model::textField(saved->items()[0], "title") == "Bee", "and its titles");
    expect(!hasAsset(*reopened.game, runtime::kMusicTracksFile),
           "tracks.yaml is generated, not a file of its own");
}

void testSlides()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const std::string id = window.addComponent(ComponentKind::Slide, window.game()->game().id);
    settle();
    expect(!id.empty(), "a slide is added");
    auto editor = [&window] {
        app::SlideEditor* found = nullptr;
        for (app::SlideEditor* candidate : window.editor()->findChildren<app::SlideEditor*>()) {
            if (!candidate->isHidden()) {
                found = candidate;
            }
        }
        expect(found != nullptr, "the slide editor");
        return found;
    };
    bool warned = false;
    for (int i = 0; i < window.issueList()->count(); ++i) {
        warned = warned || window.issueList()->item(i)->text().contains(QLatin1String("neither a picture"));
    }
    expect(warned, "a slide of nothing is a warning");

    // A picture from a file: added to slides/, given to the slide, shown.
    test::TemporaryFolder folder;
    const std::filesystem::path png = folder.path() / "My Playfield.png";
    QImage image(200, 100, QImage::Format_RGB32);
    image.fill(Qt::darkGreen);
    expect(image.save(QString::fromStdString(png.string())), "a picture");
    expect(editor()->usePictureFile(png), "the picture is added");
    settle();
    expect(hasAsset(*window.game(), "slides/my-playfield.png") &&
               model::textField(window.game()->find(id)->fields, "image") == "my-playfield.png",
           "as slides/my-playfield.png, the slide's picture");
    expect(editor()->pictures()->currentData().toString() == QLatin1String("my-playfield.png"),
           "chosen in the list");

    // Markers: added, moved, an arrow start, a side, deleted.
    app::SlideCanvas* canvas = editor()->canvas();
    canvas->addMarker(0.25, 0.5);
    canvas->addMarker(0.75, 0.125);
    settle();
    const Value* markers = window.game()->find(id)->fields.find("markers");
    expect(markers && markers->items().size() == 2 &&
               model::textField(markers->items()[0], "x") == "0.25" &&
               model::intField(markers->items()[1], "number") == 2,
           "two numbered markers");
    canvas->moveMarker(0, 0.3, 0.6);
    canvas->setArrowStart(0, QPointF(0.1, 0.9));
    settle();
    markers = window.game()->find(id)->fields.find("markers");
    expect(model::textField(markers->items()[0], "x") == "0.3" &&
               model::textField(markers->items()[0], "fromY") == "0.9",
           "moved, with where its arrow starts");
    canvas->setPointer(0, QStringLiteral("below-left"));
    settle();
    markers = window.game()->find(id)->fields.find("markers");
    expect(model::textField(markers->items()[0], "pointer") == "below-left" &&
               !markers->items()[0].find("fromX"),
           "a side replaces the drawn start");
    // Dragging the dot at the arrow's start sets its direction and length, no modifier needed.
    {
        const QPointF grip = canvas->arrowStart(markers->items()[0]);
        expect(canvas->arrowStartAt(grip) == 0, "the arrow's start has a grip");
        const QPointF target = canvas->toWidget(0.6, 0.95);
        QMouseEvent press(QEvent::MouseButtonPress, grip, canvas->mapToGlobal(grip), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &press);
        QMouseEvent move(QEvent::MouseMove, target, canvas->mapToGlobal(target), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, target, canvas->mapToGlobal(target),
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &release);
        settle();
        markers = window.game()->find(id)->fields.find("markers");
        expect(markers->items().size() == 2 &&
                   model::textField(markers->items()[0], "fromX") == "0.6" &&
                   model::textField(markers->items()[0], "fromY") == "0.95" &&
                   !markers->items()[0].find("pointer") &&
                   model::textField(markers->items()[0], "x") == "0.3",
               "the grip drags the arrow's start, not the marker");
    }
    // The canvas maps clicks onto the picture: a point of the widget and back.
    const QPointF middle = canvas->toWidget(0.5, 0.5);
    const QPointF back = canvas->toPicture(middle);
    expect(std::abs(back.x() - 0.5) < 1e-6 && std::abs(back.y() - 0.5) < 1e-6,
           "widget and picture coordinates agree");
    canvas->removeMarker(1);
    settle();
    expect(window.game()->find(id)->fields.find("markers")->items().size() == 1, "one deleted");

    // What ppuc reads.
    const Value document = runtime::slidesDocument(*window.game());
    expect(document.find("slides") && document.find("slides")->items().size() == 1 &&
               model::textField(document.find("slides")->items()[0], "image") == "my-playfield.png",
           "slides.yaml has the slide");
    window.selectComponent(id);
    settle();
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-slide.png").string()));

    // The slides' table, and undo.
    window.selectTable(ComponentKind::Slide);
    settle();
    expect(window.tableEditor()->table()->rowCount() == 1, "the slides' table");
    while (window.game()->find(id) && window.game()->find(id)->fields.find("image")) {
        window.undo();
    }
    settle();
    expect(!hasAsset(*window.game(), "slides/my-playfield.png"), "the picture goes with undo");
}

void testWiring()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    QAction* action = nullptr;
    for (QAction* candidate : window.findChildren<QAction*>()) {
        if (candidate->text().contains(QLatin1String("wiring.md"))) {
            action = candidate;
        }
    }
    expect(action != nullptr, "File has the wiring");
    action->trigger();
    settle();
    auto* dialog = window.findChild<QDialog*>(QStringLiteral("wiringDialog"));
    expect(dialog && dialog->isVisible(), "the wiring is shown");
    auto* view = dialog->findChild<QTextBrowser*>(QStringLiteral("wiring"));
    expect(view && view->toPlainText().contains(QLatin1String("Coin Door Closed")),
           "rendered, with the switches");
    dialog->close();
    test::TemporaryFolder folder;
    expect(window.saveWiring(folder.path() / "wiring.md"), "wiring.md is saved");
    const std::optional<std::string> saved = io::readTextFile(folder.path() / "wiring.md");
    expect(saved && saved->rfind("# Wiring: minimal", 0) == 0, "as Markdown");
}

// The wiring diagram: opened from the wiring page, a wire's color entered on its device, the
// sheets exported as SVG and PDF.
// The agent files: written with a new project folder, offered once for one without them, and
// written again from the File menu (the skills; an AGENTS.md there kept).
void testAgentFiles()
{
    QSettings().remove(QStringLiteral("agentFiles/declined"));
    test::TemporaryFolder folder;
    const std::filesystem::path repository = folder.path() / "PPUC_Game_Minimal";
    std::filesystem::create_directories(repository / ".git");
    const std::filesystem::path other = folder.path() / "PPUC_Game_Other";
    std::filesystem::create_directories(other / ".git");
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
               "the minimal game is imported");
        settle();
        expect(window.findChild<QMessageBox*>(QStringLiteral("agentFilesOffer")) == nullptr,
               "an imported game folder is not offered them");
        expect(window.saveToNewPlace(repository / "Minimal"), "saved as a new project folder");
        settle();
        const std::optional<std::string> agents = io::readTextFile(repository / "AGENTS.md");
        expect(agents && agents->find("ppuc-config check Minimal") != std::string::npos &&
                   std::filesystem::exists(repository / ".claude/skills/add-mode/SKILL.md"),
               "a new project folder gets AGENTS.md and the skills in its repository");
        // Saved again elsewhere, it is no new project: nothing written there.
        expect(window.saveToNewPlace(other / "Other"), "saved to another repository");
        settle();
        expect(!std::filesystem::exists(other / "AGENTS.md"), "only a new project gets them");

        // From the menu: the skills again, the author's AGENTS.md kept.
        std::filesystem::create_directories(other / ".claude/skills/add-mode");
        expect(io::writeTextFile(other / "AGENTS.md", "mine") &&
                   io::writeTextFile(other / ".claude/skills/add-mode/SKILL.md", "old"),
               "the author's files");
        QAction* action = nullptr;
        for (QAction* candidate : window.findChildren<QAction*>()) {
            if (candidate->text().contains(QLatin1String("gent Files (AGENTS.md"))) {
                action = candidate;
            }
        }
        expect(action && action->isEnabled(), "File has Write Agent Files");
        action->trigger();
        settle();
        expect(io::readTextFile(other / "AGENTS.md") == std::optional<std::string>("mine") &&
                   io::readTextFile(other / ".claude/skills/add-mode/SKILL.md") !=
                       std::optional<std::string>("old"),
               "the skills written again, AGENTS.md kept");
        std::filesystem::remove(other / "AGENTS.md");
    }
    // Opened without an AGENTS.md: offered; a No is remembered for the repository.
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString((other / "Other").string())), "opens");
        settle();
        auto* offer = window.findChild<QMessageBox*>(QStringLiteral("agentFilesOffer"));
        expect(offer && offer->isVisible(), "AGENTS.md is offered");
        offer->button(QMessageBox::No)->click();
        settle();
        expect(!std::filesystem::exists(other / "AGENTS.md"), "No writes nothing");
    }
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString((other / "Other").string())), "opens again");
        settle();
        expect(window.findChild<QMessageBox*>(QStringLiteral("agentFilesOffer")) == nullptr,
               "and it is not offered again");
    }
    QSettings().remove(QStringLiteral("agentFiles/declined"));
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString((other / "Other").string())), "opens");
        settle();
        auto* offer = window.findChild<QMessageBox*>(QStringLiteral("agentFilesOffer"));
        expect(offer != nullptr, "offered");
        offer->button(QMessageBox::Yes)->click();
        settle();
        const std::optional<std::string> agents = io::readTextFile(other / "AGENTS.md");
        expect(agents && agents->find("ppuc-config check Other") != std::string::npos,
               "Yes writes AGENTS.md naming the project folder");
    }
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString((other / "Other").string())), "opens");
        settle();
        expect(window.findChild<QMessageBox*>(QStringLiteral("agentFilesOffer")) == nullptr,
               "a repository with AGENTS.md is not asked");
    }
}

void testLampPlaces()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    edit::History history;
    const std::string id = game.game().id;
    std::string board;
    std::string matrix;
    std::string lamp;
    history.apply(game, edit::addComponent(game, ComponentKind::Board, id, &board));
    history.apply(game, edit::setField(game, board, "type", value::Value::string("Out_8x10")));
    history.apply(game, edit::addComponent(game, ComponentKind::LampMatrix, board, &matrix));
    history.apply(game, edit::addComponent(game, ComponentKind::MatrixLamp, matrix, &lamp));
    history.apply(game, edit::setField(game, lamp, "port", value::Value::integer(7)));

    app::ComponentEditor editor;
    editor.setEditHandler([&](edit::Command command) { history.apply(game, std::move(command)); });
    editor.show(&game, matrix);
    auto* place = editor.findChild<QPushButton*>(QStringLiteral("placeLamps"));
    expect(place && place->isEnabled(), "a lamp matrix offers to place its lamps");
    place->click();
    settle();
    expect(model::intField(game.find(lamp)->fields, "port") == 56,
           "WPC's lamp 11 is the first of the column on Hi_8");
    // The form as it is after the edit; the one before may still wait for its deletion.
    app::ComponentEditor after;
    after.show(&game, matrix);
    place = after.findChild<QPushButton*>(QStringLiteral("placeLamps"));
    expect(place && !place->isEnabled(), "nothing left to place");
}

void testWiringDiagram()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    window.selectPage("wiring");
    settle();
    auto* button = window.editor()->findChild<QPushButton*>(QStringLiteral("wiringDiagramButton"));
    expect(button != nullptr, "the wiring page offers the diagram");
    button->click();
    settle();
    auto* diagram = window.findChild<app::WiringDiagramWindow*>(QStringLiteral("wiringDiagram"));
    expect(diagram && diagram->isVisible() && diagram->sheets().size() == 3,
           "the diagram shows the overview and the two real boards");
    auto* missing = diagram->findChild<QLabel*>(QStringLiteral("wiringMissing"));
    expect(missing && missing->text().contains(QLatin1String("to enter")), "it counts the blank wires");
    diagram->grab();

    std::string coin;
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Switch)) {
        if (model::intField(device->fields, "number") == 22) {
            coin = device->id;
        }
    }
    diagram->setWireColor(coin, 1, QStringLiteral("Blk"));
    settle();
    const value::Value* wires = window.game()->find(coin)->fields.find("cableColors");
    expect(wires && wires->isList() && wires->items().size() == 2 && wires->items()[0].text().empty() &&
               wires->items()[1].text() == "Blk",
           "a ground wire's color is the device's second, the first left empty");
    bool drawn = false;
    for (const runtime::DiagramItem& item : diagram->sheets()[1].items) {
        drawn = drawn || (item.componentId == coin && item.wire == 1 && item.color.known);
    }
    expect(drawn, "and the diagram is drawn again with it");
    window.undo();
    settle();
    expect(window.game()->find(coin)->fields.find("cableColors") == nullptr, "undone as any edit");

    test::TemporaryFolder folder;
    const QString svg = QString::fromStdString((folder.path() / "wiring.svg").string());
    const QString pdf = QString::fromStdString((folder.path() / "wiring.pdf").string());
    expect(diagram->exportSvg(svg) && diagram->exportPdf(pdf), "exported");
    const std::optional<std::string> saved = io::readTextFile(folder.path() / "wiring.svg");
    expect(saved && saved->find("<title>Board 2</title>") != std::string::npos, "the SVG has the sheets");
    QFile file(pdf);
    expect(file.open(QIODevice::ReadOnly) && file.read(5) == "%PDF-" && file.size() > 2000,
           "the PDF is written");
    diagram->close();
}

// A board's address switch beside its number, as it must be set, following the number and the
// type as they are edited; a number the switch cannot be set to is said instead.
void testAddressSwitch()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const std::string playfield = idOf(*window.game(), ComponentKind::Board, 2);
    window.selectComponent(playfield);
    settle();
    // Found again after each edit: the form may be made anew, the old one hidden until it goes.
    auto view = [&window] {
        app::AddressSwitchView* found = nullptr;
        for (auto* candidate : window.editor()->findChildren<app::AddressSwitchView*>(
                 QStringLiteral("addressSwitch"))) {
            found = candidate->isVisibleTo(window.editor()) ? candidate : found;
        }
        expect(found != nullptr, "the board's page shows its address switch");
        return found;
    };
    auto picture = [&window] {
        app::BoardPicture* found = nullptr;
        for (auto* candidate : window.editor()->findChildren<app::BoardPicture*>(
                 QStringLiteral("boardPicture"))) {
            found = candidate->isVisibleTo(window.editor()) || !found ? candidate : found;
        }
        expect(found != nullptr, "the board's page has a place for its photo");
        return found;
    };
    for (const model::BoardType& type : model::boardTypes()) {
        expect(!app::BoardPicture::photo(type.name).isNull(), "a photo of every board type: " +
                                                                  type.name);
    }
    const std::string shown = model::boardType(
        model::textField(window.game()->find(playfield)->fields, "type"))->name;
    expect(picture()->isVisibleTo(window.editor()) &&
               picture()->shownType() == QString::fromStdString(shown),
           "the photo of the board's type");
    auto states = [view] {
        QString text;
        for (const model::AddressSwitch& position : view()->switches()) {
            text += position.on ? QLatin1Char('1') : QLatin1Char('0');
        }
        return text;
    };
    expect(states() == QLatin1String("0100") &&
               view()->caption().contains(QLatin1String("ON 2, OFF 1, 3, 4")) &&
               view()->caption().contains(QLatin1String("does not read switch 4")),
           "number 2: switch 2 ON");
    view()->grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-address-switch.png").string()));
    field<QSpinBox>(window, "number")->setValue(5);
    settle();
    expect(states() == QLatin1String("1010"), "it follows the number: 5 is switches 1 and 3");
    field<QSpinBox>(window, "number")->setValue(7);
    settle();
    expect(states() == QLatin1String("1110"), "7 is switches 1 to 3");
    auto* type = field<QComboBox>(window, "type");
    type->setCurrentIndex(type->findText(QStringLiteral("Opto_16")));
    settle();
    expect(states() == QLatin1String("1110"), "and the type: an Opto_16 has the same switch");
    expect(picture()->shownType() == QLatin1String("Opto_16"), "the photo follows the type");
    field<QSpinBox>(window, "number")->setValue(9);
    settle();
    expect(view()->switches().empty() &&
               view()->caption().contains(QLatin1String("cannot be set on the address switch")),
           "9 cannot be set, and it says so");
    expect(issueListed(window, "cannot be set on the address switch"), "the check reports it");

    const std::string host = idOf(*window.game(), ComponentKind::Board, 6);
    window.selectComponent(host);
    settle();
    expect(view()->switches().empty() &&
               view()->caption().contains(QLatin1String("no address switch")),
           "a virtual board has no switch to set");
    bool photoShown = false;
    for (auto* candidate :
         window.editor()->findChildren<app::BoardPicture*>(QStringLiteral("boardPicture"))) {
        photoShown = photoShown || candidate->isVisibleTo(window.editor());
    }
    expect(!photoShown, "nor a photo");
}

void testEffectForm()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const std::string string = window.game()->ofKind(ComponentKind::LedString).front()->id;
    const std::string effect = window.addComponent(ComponentKind::LedEffect, string);
    settle();
    window.selectComponent(effect);
    settle();

    // The mode by name, written as the number.
    auto* mode = field<QComboBox>(window, "effect");
    const int comet = mode->findText(QStringLiteral("comet (44)"));
    expect(comet >= 0, "the LED modes by name");
    mode->setCurrentIndex(comet);
    settle();
    expect(fieldOf(*window.game(), effect, "effect") == 44, "comet is 44");

    // A second color.
    auto* colors = window.editor()->fieldWidget(QStringLiteral("colors"));
    expect(colors != nullptr, "the colors");
    auto* second = colors->findChild<app::ColorEdit*>(QStringLiteral("color2"));
    auto* text = second->findChild<QLineEdit*>(QStringLiteral("colorText"));
    text->setText(QStringLiteral("FF0000"));
    Q_EMIT text->textEdited(QStringLiteral("FF0000"));
    settle();
    const Value* list = window.game()->find(effect)->fields.find("colors");
    expect(list && list->items().size() == 2 && list->items()[1].text() == "FF0000",
           "two colors");

    // The trigger, field by field.
    window.selectComponent(effect);
    settle();
    auto* source = field<QComboBox>(window, "simpleTrigger.source");
    source->setCurrentIndex(source->findData(QStringLiteral("switch")));
    settle();
    expect(model::textField(*model::fieldAt(window.game()->find(effect)->fields, "simpleTrigger"),
                            "source") == "switch",
           "triggered by a switch");

    // The string's segments, typed.
    window.selectComponent(string);
    settle();
    auto* segments = field<QLineEdit>(window, "segments");
    segments->setText(QStringLiteral("1: 1-1, 2: 1-1"));
    Q_EMIT segments->textEdited(segments->text());
    settle();
    const Value* ranges = window.game()->find(string)->fields.find("segments");
    expect(ranges && ranges->items().size() == 2 && model::intField(ranges->items()[1], "number") == 2 &&
               model::intField(ranges->items()[1], "from") == 0,
           "two numbered segments, typed from 1 and kept from 0");
    window.selectComponent(effect);
    settle();
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-effect.png").string()));
}

// An LED that mixes three lamps: the form asks for them in place of the number and the color, and
// the LED is named by all three.
void testMixedLamps()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const std::string string = window.game()->ofKind(ComponentKind::LedString).front()->id;
    std::string led;
    window.applyEdit(edit::addComponent(*window.game(), ComponentKind::Led, string, &led));
    window.selectComponent(led);
    settle();
    const auto labels = [&window] {
        QStringList shown;
        for (const QLabel* label : window.editor()->findChildren<QLabel*>()) {
            if (label->isVisibleTo(window.editor())) {
                shown << label->text().remove(QLatin1Char(':'));
            }
        }
        return shown;
    };
    QStringList shown = labels();
    expect(shown.contains(QStringLiteral("Red from lamp")) &&
               !shown.contains(QStringLiteral("Green from lamp")) &&
               shown.contains(QStringLiteral("Color")),
           "one lamp: its color, and the way to three: " +
               shown.join(QLatin1Char('|')).toStdString());
    for (const auto& [key, number] :
         {std::pair{"red", 101}, std::pair{"green", 102}, std::pair{"blue", 339}}) {
        const auto boxes = window.editor()->findChildren<QSpinBox*>(QString::fromLatin1(key));
        expect(!boxes.isEmpty(), std::string("the form has ") + key);
        expect(!boxes.back()->keyboardTracking(), "a number is taken when it is complete");
        boxes.back()->setValue(number);
        settle();
        expect(model::intField(window.game()->find(led)->fields, key) == number,
               std::string("typed into ") + key);
    }
    shown = labels();
    expect(shown.contains(QStringLiteral("Green from lamp")) &&
               shown.contains(QStringLiteral("Blue from lamp")) &&
               !shown.contains(QStringLiteral("Color")),
           "three lamps: no color: " + shown.join(QLatin1Char('|')).toStdString());
    expect(app::ComponentEditor::componentLabel(*window.game()->find(led))
               .contains(QStringLiteral("101/102/339")),
           "named by the three");
}

// LED strings on the PPUC/CPU: a place of its own in the tree where that is the bus master, and
// the string's form offers it as a board, with its four ports.
void testCpuLedStrings()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const std::string machine = window.game()->game().id;
    const auto inTree = [&](const QString& text) -> QTreeWidgetItem* {
        const auto found = window.tree()->findItems(text, Qt::MatchExactly | Qt::MatchRecursive);
        return found.isEmpty() ? nullptr : found.front();
    };
    // The form's current widget: the one before is hidden and deleted later.
    const auto current = [&](const char* key) -> QComboBox* {
        const auto all = window.editor()->findChildren<QComboBox*>(QString::fromLatin1(key));
        expect(!all.isEmpty(), std::string("the form has a field ") + key);
        return all.back();
    };
    const std::string string = window.game()->ofKind(ComponentKind::LedString).front()->id;
    window.selectComponent(string);
    settle();
    expect(!inTree(QStringLiteral("PPUC/CPU")) &&
               current("board")->findText(QStringLiteral("PPUC/CPU")) < 0,
           "no PPUC/CPU while the machine does not say it has one");

    window.applyEdit(edit::setField(*window.game(), machine, "rs485.master", Value::plain("cpu")));
    settle();
    expect(inTree(QStringLiteral("PPUC/CPU")) != nullptr, "among the boards once it is the master");
    std::string added;
    window.applyEdit(edit::addComponent(*window.game(), ComponentKind::LedString, machine, &added));
    settle();
    window.selectComponent(added);
    settle();
    QTreeWidgetItem* item = window.tree()->currentItem();
    expect(item && item->parent() && item->parent()->text(0) == QStringLiteral("PPUC/CPU") &&
               item->toolTip(0) == QStringLiteral("Connector 1"),
           "a string added there is below it, on connector 1");
    auto* board = current("board");
    auto* port = current("port");
    expect(board->currentText() == QStringLiteral("PPUC/CPU") && port->count() == 4 &&
               port->currentText() == QStringLiteral("1"),
           "its form shows the PPUC/CPU and the four ports: " + board->currentText().toStdString() +
               ", " + std::to_string(port->count()) + ", " + port->currentText().toStdString());
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-cpu-leds.png").string()));

    // The minimal game's own string moved there in the form: the port goes with it.
    window.selectComponent(string);
    settle();
    board = current("board");
    board->setCurrentIndex(board->findText(QStringLiteral("PPUC/CPU")));
    settle();
    expect(model::isOnCpu(*window.game(), *window.game()->find(string)) &&
               model::intField(window.game()->find(string)->fields, "port") == 22,
           "moved onto the PPUC/CPU, on the next port");
    window.undo();
    settle();
    expect(model::intField(window.game()->find(string)->fields, "port") == 29,
           "one undo takes both back");

    // The master changed to an adapter: the string stays in sight.
    window.applyEdit(edit::setField(*window.game(), machine, "rs485.master", Value::plain("usb")));
    settle();
    expect(inTree(QStringLiteral("PPUC/CPU")) && !inTree(QStringLiteral("Not placed")),
           "with a USB adapter its string is still under the PPUC/CPU, to be moved");
}

// The boards under the playfield, seen from below, and the RS485 bus: where a board is built in,
// its place on the bus, the jumpers to set (model/BoardHardware.h).
void testPlayfieldBoards()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const std::string cabinet = idOf(*window.game(), ComponentKind::Board, 1);
    const std::string playfield = idOf(*window.game(), ComponentKind::Board, 2);
    // Where the boards are built in is set below, from their names.
    window.applyEdit(edit::setField(*window.game(), playfield, "busPosition", Value::integer(1)));
    window.applyEdit(edit::setField(*window.game(), cabinet, "busPosition", Value::integer(2)));
    Value rs485 = Value::map();
    rs485.set("master", Value::plain("usb"));
    rs485.set("adapterResistors", Value::plain("termination"));
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id, "rs485", rs485));
    settle();

    // The board's form: its PCB, linked, and what to set on it.
    window.selectComponent(cabinet);
    settle();
    auto* hardware = window.editor()->findChild<QLabel*>(QStringLiteral("boardHardware"));
    expect(hardware && hardware->text().contains(QLatin1String("github.com/PPUC/Hardware_IO_16_8_1")) &&
               hardware->text().contains(QLatin1String("100")) &&
               hardware->text().contains(QLatin1String("close JP2")),
           "the form links the hardware and says to terminate the last board: " +
               (hardware ? hardware->text().toStdString() : std::string("none")));
    window.applyEdit(edit::setField(*window.game(), cabinet, "mount", Value::plain("cabinet")));
    settle();
    auto* mount = qobject_cast<QComboBox*>(window.editor()->fieldWidget("mount"));
    expect(mount && mount->findText(QStringLiteral("Under the playfield")) >= 0,
           "where it is built in, in words");

    // The machine's wiring page: the master, and the notes for the whole bus.
    window.selectComponent(window.game()->game().id);
    settle();
    window.selectPage("wiring");
    settle();
    expect(window.editor()->fieldWidget("rs485.master") != nullptr, "the bus master on the wiring page");
    expect(window.editor()->fieldWidget("rs485.adapterResistors") != nullptr,
           "a USB adapter's resistors with a USB adapter");
    {
        // The adapter's resistors only with an adapter: the form follows the master's choice.
        auto* master = qobject_cast<QComboBox*>(window.editor()->fieldWidget("rs485.master"));
        master->setCurrentIndex(master->findData(QStringLiteral("cpu")));
        settle();
        expect(window.editor()->fieldWidget("rs485.adapterResistors") == nullptr,
               "no adapter's resistors with the PPUC/CPU");
        master = qobject_cast<QComboBox*>(window.editor()->fieldWidget("rs485.master"));
        master->setCurrentIndex(master->findData(QStringLiteral("usb")));
        settle();
        expect(window.editor()->fieldWidget("rs485.adapterResistors") != nullptr,
               "and back with the adapter");
    }
    auto* notes = window.editor()->findChild<QLabel*>(QStringLiteral("busNotes"));
    expect(notes && notes->text().contains(QLatin1String("adapter terminates the start")) &&
               notes->text().contains(QLatin1String("Close JP1, JP3 on this board")),
           "the wiring page says what to set on the bus");

    // From below: the picture mirrored, the playfield's board placed by a click.
    window.selectPage("playfield");
    settle();
    app::PlayfieldPage* page = nullptr;
    for (app::PlayfieldPage* candidate : window.editor()->findChildren<app::PlayfieldPage*>()) {
        if (!candidate->isHidden()) {
            page = candidate;
        }
    }
    expect(page != nullptr, "the playfield page");
    expect(window.editor()->fieldWidget("playfieldSize.width") != nullptr,
           "the playfield's size on its page");
    // A playfield picture: the left half lighter, to see the mirror.
    test::TemporaryFolder folder;
    QImage image(200, 400, QImage::Format_RGB32);
    image.fill(QColor(0x30, 0x30, 0x60));
    for (int y = 0; y < 400; ++y) {
        for (int x = 0; x < 100; ++x) {
            image.setPixelColor(x, y, QColor(0x60, 0x60, 0xa0));
        }
    }
    const std::filesystem::path png = folder.path() / "playfield.png";
    expect(image.save(QString::fromStdString(png.string())), "a picture");
    expect(page->addPicture(png), "added");
    settle();
    // The page is built again for the new picture.
    page = nullptr;
    for (app::PlayfieldPage* candidate : window.editor()->findChildren<app::PlayfieldPage*>()) {
        if (!candidate->isHidden() && !candidate->parentWidget()->isHidden()) {
            page = candidate;
        }
    }
    expect(page != nullptr, "the playfield page again");
    page->setShow(app::PlayfieldPage::Show::Boards);
    app::PlayfieldCanvas* canvas = page->canvas();
    canvas->resize(400, 800);
    // Board 2 is built in nowhere yet: its name suggests the playfield, a step takes it.
    expect(!page->suggestButton()->isHidden() &&
               page->busNotes()->text().contains(QLatin1String("No board is placed yet")),
           "no board under the playfield yet, and a suggestion for it");
    page->takeSuggestedMounts();
    settle();
    expect(model::boardMount(*window.game()->find(playfield)) == model::BoardMount::Playfield &&
               model::boardMount(*window.game()->find(cabinet)) == model::BoardMount::Cabinet,
           "Playfield 2 is under the playfield now, the cabinet's board stays");
    window.undo();
    settle();
    expect(model::boardMount(*window.game()->find(playfield)) == model::BoardMount::Unknown,
           "one step, undone");
    // Undo builds the page again.
    page = nullptr;
    for (app::PlayfieldPage* candidate : window.editor()->findChildren<app::PlayfieldPage*>()) {
        if (!candidate->isHidden() && !candidate->parentWidget()->isHidden()) {
            page = candidate;
        }
    }
    expect(page != nullptr, "the playfield page after undo");
    canvas = page->canvas();
    canvas->resize(400, 800);
    page->setShow(app::PlayfieldPage::Show::Boards);
    // From below, no art: plain plywood until the table gives holes and inserts.
    // The playfield's picture is the right part of the picture, the cabinet and the backbox
    // left of it (shown on its right, mirrored).
    const int playfieldLeft = canvas->picture().width() - 200;
    expect(canvas->picture().toImage().pixelColor(playfieldLeft + 50, 200) == app::plywoodColor() &&
               !page->undersideButton()->isHidden(),
           "from below, plywood instead of the playfield's art");
    expect(canvas->mirrored() && canvas->toWidget(0.25, 0.5).x() > canvas->toWidget(0.75, 0.5).x(),
           "seen from below, left and right change sides");
    {
        // The markers an insert's size on the playfield, however wide the cabinet beside it.
        canvas->resize(3000, 1500);
        const double across = std::abs(canvas->toWidget(page->areaPoint(model::BoardMount::Playfield, 0, 0.5).x(), 0.5).x() -
                                       canvas->toWidget(page->areaPoint(model::BoardMount::Playfield, 1, 0.5).x(), 0.5).x());
        expect(across * 0.012 > 4.5 && std::abs(canvas->dotRadius() - across * 0.012) < 0.5,
               "markers by the playfield's width, not the picture's: " + std::to_string(canvas->dotRadius()));
        canvas->resize(400, 800);
    }
    expect(page->devices()->topLevelItemCount() == 3 && !page->busNotes()->isHidden() && page->busNotes()->text().contains(QLatin1String("terminates the start")),
           "the bus master and both real boards listed, with the bus's notes");
    expect(canvas->areas().size() == 2 && canvas->toWidget(canvas->areas()[0].rect.center().x(), 0.5).x() >
                                              canvas->toWidget(page->areaPoint(model::BoardMount::Playfield, 0, 0.5).x(), 0.5).x(),
           "the cabinet and the backbox, on the right of the playfield as shown");
    page->selectDevice(cabinet);
    {
        // Beside the playfield, between it and the cabinet: nothing is placed.
        const QPointF beside = page->areaPoint(model::BoardMount::Playfield, -0.12, 0.5);
        expect(!page->areaAt(beside), "beside the areas is none of them");
        Q_EMIT canvas->placeRequested(beside.x(), beside.y());
        settle();
        expect(!window.game()->find(cabinet)->fields.find("underside"), "nothing placed beside the areas");
    }
    page->selectDevice(playfield);
    {
        const QPointF on = page->areaPoint(model::BoardMount::Playfield, 0.3, 0.4);
        Q_EMIT canvas->placeRequested(on.x(), on.y());
    }
    settle();
    expect(model::boardMount(*window.game()->find(playfield)) == model::BoardMount::Playfield,
           "a board built in nowhere is under the playfield once placed there");
    std::optional<model::UndersidePlacement> at = model::undersidePlacement(*window.game()->find(playfield));
    expect(at && std::abs(at->x - 0.3) < 1e-3 && std::abs(at->y - 0.4) < 1e-3 && at->rotation == 0,
           "placed where clicked, as a playfield position");
    expect(canvas->boards().size() == 1 && canvas->boards()[0].outline.size() == 4,
           "the board in its size");
    expect(canvas->boards()[0].label == QLatin1String("2") && canvas->boards()[0].bus == 1 &&
               canvas->boards()[0].details.contains(QLatin1String("Board 2")) &&
               canvas->boards()[0].details.contains(QLatin1String("RS485 bus: 1")),
           "labelled by its number, its bus place in a circle, the rest in its tooltip: " +
               canvas->boards()[0].details.toStdString());
    expect(canvas->bus().size() == 3 && !canvas->bus()[0].placed && canvas->bus()[1].placed &&
               !canvas->bus()[2].placed &&
               canvas->areas()[0].rect.contains(canvas->bus()[2].at),
           "the bus: the adapter, the board below, the cabinet's board not placed yet in the cabinet");

    // The bus cable laid with corners: the line dragged makes one, the corner dragged moves,
    // a double-click takes it away; a click on the line places nothing.
    {
        const std::string master = window.game()->game().id;
        auto mouse = [&](QEvent::Type type, const QPointF& at, Qt::MouseButton button, Qt::MouseButtons buttons) {
            QMouseEvent event(type, at, canvas->mapToGlobal(at), button, buttons, Qt::NoModifier);
            QCoreApplication::sendEvent(canvas, &event);
        };
        const QPointF a = canvas->toWidget(canvas->bus()[0].at.x(), canvas->bus()[0].at.y());
        const QPointF b = canvas->toWidget(canvas->bus()[1].at.x(), canvas->bus()[1].at.y());
        const QPointF middle = (a + b) / 2;
        expect(canvas->routeLineAt(middle) && canvas->routeLineAt(middle)->first == 0 && !canvas->routeCornerAt(middle),
               "the line between the master and the first board");
        const std::optional<model::UndersidePlacement> before = model::undersidePlacement(*window.game()->find(playfield));
        mouse(QEvent::MouseButtonPress, middle, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, middle, Qt::LeftButton, Qt::NoButton);
        settle();
        expect(!window.game()->game().fields.find("rs485")->find("route") &&
                   std::abs(model::undersidePlacement(*window.game()->find(playfield))->x - before->x) < 1e-9,
               "a click on the line: no corner, nothing placed");
        const QPointF bent = middle + QPointF(40, 0);
        mouse(QEvent::MouseButtonPress, middle, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseMove, bent, Qt::NoButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, bent, Qt::LeftButton, Qt::NoButton);
        settle();
        std::vector<std::pair<double, double>> corners = model::busRoute(*window.game(), master, playfield);
        expect(corners.size() == 1 && canvas->route().size() == 2 && canvas->route()[0].size() == 1,
               "a corner made by dragging the line, kept by the machine");
        QPointF corner = canvas->toWidget(canvas->route()[0][0].x(), canvas->route()[0][0].y());
        expect(std::hypot(corner.x() - bent.x(), corner.y() - bent.y()) < 1.5, "where it was let go");
        const QPointF moved = bent + QPointF(0, 30);
        mouse(QEvent::MouseButtonPress, corner, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseMove, moved, Qt::NoButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, moved, Qt::LeftButton, Qt::NoButton);
        settle();
        corner = canvas->toWidget(canvas->route()[0][0].x(), canvas->route()[0][0].y());
        expect(model::busRoute(*window.game(), master, playfield).size() == 1 &&
                   std::hypot(corner.x() - moved.x(), corner.y() - moved.y()) < 1.5,
               "the corner dragged elsewhere");
        mouse(QEvent::MouseButtonDblClick, corner, Qt::LeftButton, Qt::LeftButton);
        settle();
        expect(model::busRoute(*window.game(), master, playfield).empty() &&
                   !window.game()->game().fields.find("rs485")->find("route") && canvas->route()[0].isEmpty(),
               "a double-click takes it away: straight again");
    }

    // Turned, and dragged with the mouse.
    page->turnBoard(playfield, 90, true);
    settle();
    at = model::undersidePlacement(*window.game()->find(playfield));
    expect(at && at->rotation == 90, "turned a quarter");
    const QPointF from = canvas->toWidget(canvas->boards()[0].centre.x(), canvas->boards()[0].centre.y());
    const QPointF to = from + QPointF(0, 40);
    QMouseEvent press(QEvent::MouseButtonPress, from, canvas->mapToGlobal(from), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(canvas, &press);
    QMouseEvent move(QEvent::MouseMove, to, canvas->mapToGlobal(to), Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QCoreApplication::sendEvent(canvas, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, to, canvas->mapToGlobal(to), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(canvas, &release);
    settle();
    const std::optional<model::UndersidePlacement> dragged =
        model::undersidePlacement(*window.game()->find(playfield));
    expect(dragged && dragged->y < at->y - 0.01 && std::abs(dragged->x - at->x) < 1e-3 &&
               dragged->rotation == 90,
           "dragged towards the flippers, its turn kept");

    // Turned by a corner: grabbed and dragged 30 degrees counter-clockwise around its centre.
    {
        const QPointF centre = canvas->toWidget(canvas->boards()[0].centre.x(), canvas->boards()[0].centre.y());
        const QPointF corner = canvas->toWidget(canvas->boards()[0].outline[0].x(), canvas->boards()[0].outline[0].y());
        expect(canvas->boardCornerAt(corner) == 0 && canvas->boardCornerAt(centre) < 0,
               "a board's corner can be grabbed, its middle is for moving");
        const double turn = -30 * M_PI / 180; // counter-clockwise on a widget whose y points down
        const QPointF d = corner - centre;
        const QPointF target = centre + QPointF(d.x() * std::cos(turn) - d.y() * std::sin(turn),
                                                d.x() * std::sin(turn) + d.y() * std::cos(turn));
        QMouseEvent grabCorner(QEvent::MouseButtonPress, corner, canvas->mapToGlobal(corner), Qt::LeftButton,
                               Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(canvas, &grabCorner);
        QMouseEvent turnCorner(QEvent::MouseMove, target, canvas->mapToGlobal(target), Qt::NoButton,
                               Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(canvas, &turnCorner);
        expect(std::abs(canvas->turningBy() - 30) < 1e-9, "turning shows its angle while dragged");
        QMouseEvent letGo(QEvent::MouseButtonRelease, target, canvas->mapToGlobal(target), Qt::LeftButton,
                          Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(canvas, &letGo);
        settle();
        const std::optional<model::UndersidePlacement> turned =
            model::undersidePlacement(*window.game()->find(playfield));
        expect(turned && std::abs(turned->rotation - 120) < 1e-9 && std::abs(turned->x - dragged->x) < 1e-9 &&
                   std::abs(turned->y - dragged->y) < 1e-9,
               "turned by its corner, 30 degrees on top of the quarter, in place");
        const QPointF now = canvas->toWidget(canvas->boards()[0].outline[0].x(), canvas->boards()[0].outline[0].y());
        expect(std::hypot(now.x() - target.x(), now.y() - target.y()) < 3,
               "the corner stays where it was let go");
        window.undo();
        settle();
        expect(model::undersidePlacement(*window.game()->find(playfield))->rotation == 90,
               "a turn by the corner is undone in one step");
        page = nullptr;
        for (app::PlayfieldPage* candidate : window.editor()->findChildren<app::PlayfieldPage*>()) {
            if (!candidate->isHidden() && !candidate->parentWidget()->isHidden()) {
                page = candidate;
            }
        }
        expect(page != nullptr, "the playfield page after the turn is undone");
        canvas = page->canvas();
        canvas->resize(400, 800);
        page->setShow(app::PlayfieldPage::Show::Boards);
    }
    canvas->grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-boards.png").string()));

    // The cabinet's board last: its termination is the badge's when it is under the playfield.
    window.applyEdit(edit::setField(*window.game(), cabinet, "busPosition", std::nullopt));
    settle();
    page->setShow(app::PlayfieldPage::Show::Boards);
    expect(canvas->boards().size() == 1 && canvas->boards()[0].badge == QLatin1String("JP2") &&
               canvas->boards()[0].details.contains(QLatin1String("close JP2")),
           "the last board on the bus marks its termination jumper, the hint in its tooltip");
    window.applyEdit(edit::setField(*window.game(), cabinet, "busPosition", Value::integer(2)));
    settle();
    page->setShow(app::PlayfieldPage::Show::Boards);

    // The cabinet's board placed in the cabinet's bottom, and turned there.
    page->selectDevice(cabinet);
    {
        const QPointF in = page->areaPoint(model::BoardMount::Cabinet, 0.25, 0.2);
        const std::optional<std::pair<model::BoardMount, QPointF>> area = page->areaAt(in);
        expect(area && area->first == model::BoardMount::Cabinet && std::abs(area->second.x() - 0.25) < 1e-9 &&
                   std::abs(area->second.y() - 0.2) < 1e-9,
               "a point of the cabinet's bottom and back");
        Q_EMIT canvas->placeRequested(in.x(), in.y());
    }
    settle();
    at = model::undersidePlacement(*window.game()->find(cabinet));
    expect(model::boardMount(*window.game()->find(cabinet)) == model::BoardMount::Cabinet && at &&
               std::abs(at->x - 0.25) < 1e-3 && std::abs(at->y - 0.2) < 1e-3,
           "placed in the cabinet's bottom, as fractions of it");
    expect(canvas->boards().size() == 2 && canvas->areas()[0].rect.contains(canvas->boards()[0].centre) &&
               canvas->bus()[2].placed,
           "drawn in the cabinet, the bus through it");
    page->turnBoard(cabinet, 90, true);
    settle();
    {
        // Turned a quarter counter-clockwise as seen: its KiCad top edge on its left.
        const QPolygonF& outline = canvas->boards()[0].outline;
        const QPointF a = canvas->toWidget(outline[0].x(), outline[0].y());
        const QPointF b = canvas->toWidget(outline[1].x(), outline[1].y());
        const QPointF c = canvas->toWidget(canvas->boards()[0].centre.x(), canvas->boards()[0].centre.y());
        expect(std::abs(a.x() - b.x()) < 1 && a.x() < c.x(), "turned in the cabinet as seen");
    }
    // Dragged into the backbox: built in there now.
    {
        const QPointF into = page->areaPoint(model::BoardMount::Backbox, 0.5, 0.5);
        Q_EMIT canvas->boardMoved(cabinet, into.x(), into.y());
    }
    settle();
    expect(model::boardMount(*window.game()->find(cabinet)) == model::BoardMount::Backbox &&
               model::undersidePlacement(*window.game()->find(cabinet))->rotation == 90,
           "moved into the backbox, which is where it is built in now, its turn kept");

    // The bus master: the PPUC/CPU, built in where it is placed; the bus starts there.
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id, "rs485.master", Value::plain("cpu")));
    settle();
    page->setShow(app::PlayfieldPage::Show::Boards);
    page->selectDevice(window.game()->game().id);
    {
        const QPointF in = page->areaPoint(model::BoardMount::Backbox, 0.2, 0.8);
        Q_EMIT canvas->placeRequested(in.x(), in.y());
    }
    settle();
    expect(model::masterMount(*window.game()) == model::MasterMount::Backbox && model::masterPlacement(*window.game()) &&
               std::abs(model::masterPlacement(*window.game())->x - 0.2) < 1e-3,
           "the PPUC/CPU placed in the backbox");
    expect(!canvas->boards().empty() && canvas->boards()[0].master &&
               canvas->boards()[0].label == QLatin1String("CPU") &&
               canvas->areas()[1].rect.contains(canvas->boards()[0].centre) && canvas->bus()[0].placed &&
               canvas->bus()[0].id == window.game()->game().id &&
               std::abs(canvas->bus()[0].at.x() - canvas->boards()[0].centre.x()) < 1e-9,
           "drawn there, and the bus starts at it");
    page->turnBoard(window.game()->game().id, 90, true);
    settle();
    expect(model::masterPlacement(*window.game())->rotation == 90, "the master turned");
    // Outside the machine: a tag beside the cabinet's front.
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id, "rs485.masterMount", Value::plain("outside")));
    settle();
    page->setShow(app::PlayfieldPage::Show::Boards);
    expect(!canvas->bus()[0].placed && canvas->bus()[0].at.y() > canvas->areas()[0].rect.bottom() &&
               std::none_of(canvas->boards().begin(), canvas->boards().end(),
                            [](const app::PlayfieldCanvas::BoardBox& box) { return box.master; }),
           "a master outside the machine starts the bus beside the cabinet's front");
    canvas->grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-boards-cabinet.png").string()));
    page->setShow(app::PlayfieldPage::Show::Switches);
    expect(!canvas->mirrored() && canvas->boards().empty() && page->undersideButton()->isHidden(),
           "the devices again from above");

    // The playfield from below of a table: the project's, shown instead of the plywood.
    QImage holes(200, 400, QImage::Format_RGB32);
    holes.fill(QColor(0x12, 0x34, 0x56));
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    holes.save(&buffer, "PNG");
    page->setShow(app::PlayfieldPage::Show::Boards);
    expect(page->setUnderside(std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()))),
           "the underside stored");
    settle();
    expect(hasAsset(*window.game(), "project/media/underside/playfield.png"),
           "as project media, by the playfield it belongs to");
    page = nullptr;
    for (app::PlayfieldPage* candidate : window.editor()->findChildren<app::PlayfieldPage*>()) {
        if (!candidate->isHidden() && !candidate->parentWidget()->isHidden()) {
            page = candidate;
        }
    }
    expect(page != nullptr, "the playfield page once more");
    page->setShow(app::PlayfieldPage::Show::Boards);
    expect(page->canvas()->picture().toImage().pixelColor(page->canvas()->picture().width() - 150, 200) ==
               QColor(0x12, 0x34, 0x56),
           "the underside shown from below");
    const std::vector<std::string> offered = page->pictures();
    expect(std::find(offered.begin(), offered.end(), std::string("project/media/underside/playfield.png")) ==
               offered.end(),
           "and not offered as a picture of its own");
    page->setShow(app::PlayfieldPage::Show::Switches);

    // The project's own table: a variant's <Table>.vpx, for its playfield or the machine's.
    {
        model::Game game;
        Value fields = Value::map();
        fields.set("title", Value::string("Lua"));
        const std::string lua = game.add(ComponentKind::Variant, fields).id;
        expect(!app::knownTable(game, "") && !app::knownTable(game, lua), "no table yet");
        const std::filesystem::path vpx = folder.path() / "Table.vpx";
        expect(io::writeTextFile(vpx, "vpx"), "a table file");
        model::Asset table;
        table.path = runtime::variantFilesPrefix(lua) + "Table.vpx";
        table.sourceFile = vpx;
        game.assets().push_back(table);
        expect(app::knownTable(game, lua) == vpx && app::knownTable(game, "") == vpx,
               "the variant's table, for its playfield and for the machine's it shows");
        model::Asset own;
        own.path = runtime::variantFilesPrefix(lua) + runtime::kPlayfieldPicture;
        own.bytes = std::make_shared<const std::string>("png");
        game.assets().push_back(own);
        expect(!app::knownTable(game, ""), "not for the machine's when it has a playfield of its own");
        // The machine's table field, a path: for the machine's playfield and every variant
        // without a table of its own; a variant's field before its table folder's.
        const std::filesystem::path central = folder.path() / "Central.vpx";
        expect(io::writeTextFile(central, "vpx"), "the machine's table");
        game.game().fields.set("vpxTable", Value::string(central.generic_string()));
        expect(app::knownTable(game, "") == central, "the machine's table for its playfield");
        Value other = Value::map();
        other.set("title", Value::string("Other"));
        const std::string plain = game.add(ComponentKind::Variant, other).id;
        expect(app::knownTable(game, plain) == central, "and for a variant without one");
        const std::filesystem::path trinity = folder.path() / "Trinity.vpx";
        expect(io::writeTextFile(trinity, "vpx"), "a variant's own table");
        game.find(lua)->fields.set("vpxTable", Value::string(trinity.generic_string()));
        expect(app::knownTable(game, lua) == trinity, "a variant's own table field first");
    }

    // A table in the project folder is kept as a path relative to it, the table never.
    {
        const std::filesystem::path projectFolder = folder.path() / "Project";
        expect(window.saveTo(projectFolder), "saved as a project folder");
        const std::filesystem::path inside = projectFolder / "tables" / "machine" / "Machine.vpx";
        std::filesystem::create_directories(inside.parent_path());
        expect(io::writeTextFile(inside, "vpx"), "a table in the project folder");
        expect(app::tableFieldValue(inside) == "tables/machine/Machine.vpx",
               "relative to the project folder: " + app::tableFieldValue(inside));
        const std::filesystem::path outside = folder.path() / "Elsewhere.vpx";
        expect(io::writeTextFile(outside, "vpx"), "a table elsewhere");
        expect(std::filesystem::path(app::tableFieldValue(outside)).is_absolute(), "absolute elsewhere");

        window.selectComponent(window.game()->game().id);
        window.selectPage("machine");
        settle();
        expect(window.editor()->findChild<QGroupBox*>(QStringLiteral("vpxTable")) != nullptr,
               "the machine's page has its VPX table");
        window.editor()->setVpxTable(window.game()->game().id, inside);
        settle();
        expect(model::textField(window.game()->game().fields, "vpxTable") == "tables/machine/Machine.vpx",
               "set as a path");
        expect(app::knownTable(*window.game(), "") == projectFolder / "tables/machine/Machine.vpx",
               "and found again through the project folder");
        auto* shown = window.editor()->findChild<QLabel*>(QStringLiteral("vpxTablePath"));
        expect(shown && shown->text().contains(QLatin1String("tables/machine/Machine.vpx")),
               "the page shows the path");
        bool listed = false;
        for (const model::Asset& asset : window.game()->assets()) {
            listed = listed || asset.path.find("Machine.vpx") != std::string::npos;
        }
        expect(!listed, "the table is no file of the project");

        // The backglass beside it: the same box, its own field.
        expect(window.editor()->findChild<QGroupBox*>(QStringLiteral("directb2s")) != nullptr,
               "the machine's page has its backglass");
        const std::filesystem::path b2s = folder.path() / "Elsewhere.directb2s";
        expect(io::writeTextFile(b2s, "b2s"), "a backglass elsewhere");
        expect(window.editor()->copyTableFile(window.game()->game().id, "directb2s", b2s), "copied in");
        settle();
        expect(model::textField(window.game()->game().fields, "directb2s") ==
                       "tables/vpx-tables/Elsewhere.directb2s" &&
                   model::textField(window.game()->game().fields, "vpxTable") == "tables/machine/Machine.vpx",
               "the backglass a copy in the project, the table as it was");
        auto* b2sShown = window.editor()->findChild<QLabel*>(QStringLiteral("directb2sPath"));
        expect(b2sShown && b2sShown->text().contains(QLatin1String("A copy in the project")), "the box says so");
        window.editor()->setTableFile(window.game()->game().id, "directb2s", std::nullopt);
        settle();
        // The PUP and AltSound packs and the ROM: the same box each.
        for (const char* box : {"pupPack", "altsoundPack", "romFile"}) {
            expect(window.editor()->findChild<QGroupBox*>(QString::fromLatin1(box)) != nullptr &&
                       !window.editor()->findChild<QPushButton*>(QStringLiteral("deactivate") +
                                                                 QString::fromLatin1(box).left(1).toUpper() +
                                                                 QString::fromLatin1(box).mid(1)),
                   std::string("the machine's ") + box + ", without Deactivate");
        }
        // A variant: inherits, deactivates, inherits again.
        {
            const std::string variantId = runtime::variants(*window.game()).front()->id;
            window.selectComponent(variantId);
            settle();
            auto* romBox = window.editor()->findChild<QGroupBox*>(QStringLiteral("romFile"));
            auto* off = window.editor()->findChild<QPushButton*>(QStringLiteral("deactivateRomFile"));
            expect(romBox && off && off->isEnabled(), "a variant's ROM box can deactivate");
            off->click();
            settle();
            const Value* rom = window.game()->find(variantId)->fields.find("romFile");
            // The page built again: its newest label (the old one may wait to be deleted).
            const QList<QLabel*> shownLabels = window.editor()->findChildren<QLabel*>(QStringLiteral("romFilePath"));
            QLabel* romShown = shownLabels.isEmpty() ? nullptr : shownLabels.back();
            expect(rom && !rom->isString() && rom->toBool() == false && romShown &&
                       romShown->text().contains(QLatin1String("Deactivated")),
                   "deactivated: false, and the box says so");
            const QList<QPushButton*> inherits = window.editor()->findChildren<QPushButton*>(QStringLiteral("clearRomFile"));
            QPushButton* inherit = inherits.isEmpty() ? nullptr : inherits.back();
            expect(inherit && inherit->isEnabled() && inherit->text() == QLatin1String("Inherit"), "Inherit");
            inherit->click();
            settle();
            expect(!window.game()->find(variantId)->fields.find("romFile"), "inherits the machine's again");
            window.selectComponent(window.game()->game().id);
            window.selectPage("machine");
            settle();
            // The variant's page gone for good, not waiting to be deleted.
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }

        // A table elsewhere: copied into the project, or referenced where it is.
        const std::string machine = window.game()->game().id;
        expect(window.editor()->copyVpxTable(machine, outside), "copied into the project");
        settle();
        expect(model::textField(window.game()->game().fields, "vpxTable") == "tables/vpx-tables/Elsewhere.vpx" &&
                   std::filesystem::exists(projectFolder / "tables/vpx-tables/Elsewhere.vpx") &&
                   std::filesystem::exists(outside),
               "a copy in the project's tables folder, the file left where it was");
        shown = window.editor()->findChild<QLabel*>(QStringLiteral("vpxTablePath"));
        expect(shown && shown->text().contains(QLatin1String("A copy in the project")) &&
                   !window.editor()->findChild<QPushButton*>(QStringLiteral("copyVpxTable")),
               "the page says it is a copy");
        window.editor()->setVpxTable(machine, outside);
        settle();
        shown = window.editor()->findChild<QLabel*>(QStringLiteral("vpxTablePath"));
        auto* copyIn = window.editor()->findChild<QPushButton*>(QStringLiteral("copyVpxTable"));
        expect(shown && shown->text().contains(QLatin1String("Referenced where it is")) && copyIn,
               "a reference, which can be copied in");

        // Save As: the reference embedded as a copy in the new place.
        const std::filesystem::path moved = folder.path() / "Moved";
        expect(window.saveToNewPlace(moved, true), "saved to a new place");
        settle();
        expect(model::textField(window.game()->game().fields, "vpxTable") == "tables/vpx-tables/Elsewhere.vpx" &&
                   std::filesystem::exists(moved / "tables/vpx-tables/Elsewhere.vpx") && !window.isModified(),
               "the referenced table embedded in the saved project");
        // Saved again elsewhere, keeping references: the project's copy goes along all the same.
        const std::filesystem::path third = folder.path() / "Third.ppuc";
        expect(window.saveToNewPlace(third, false), "saved as a project file");
        settle();
        expect(model::textField(window.game()->game().fields, "vpxTable") ==
                       "Third tables/vpx-tables/Elsewhere.vpx" &&
                   std::filesystem::exists(folder.path() / "Third tables/vpx-tables/Elsewhere.vpx"),
               "the project's copy beside the project file");
    }
}

void testPlayfield()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    window.selectPage("playfield");
    settle();
    auto page = [&window] {
        app::PlayfieldPage* found = nullptr;
        for (app::PlayfieldPage* candidate : window.editor()->findChildren<app::PlayfieldPage*>()) {
            if (!candidate->isHidden() && !candidate->parentWidget()->isHidden()) {
                found = candidate;
            }
        }
        expect(found != nullptr, "the playfield page");
        return found;
    };
    page()->setShow(app::PlayfieldPage::Show::Switches);
    expect(page()->devices()->topLevelItemCount() == 5, "the five switches to place");

    // A location picture of the project.
    test::TemporaryFolder folder;
    QImage image(100, 200, QImage::Format_RGB32);
    image.fill(Qt::darkBlue);
    const std::filesystem::path png = folder.path() / "switches.png";
    expect(image.save(QString::fromStdString(png.string())), "a picture");
    expect(page()->addPicture(png), "added");
    settle();
    expect(hasAsset(*window.game(), std::string(model::kProjectMediaFolder) + "locations/switches.png"),
           "into project/media/locations/");
    expect(page()->pictures().size() == 1, "and offered");

    // Place a switch by clicking, move it, take it off.
    const std::string coin = idOf(*window.game(), ComponentKind::Switch, 22);
    page()->selectDevice(coin);
    Q_EMIT page()->canvas()->placeRequested(0.25, 0.5);
    settle();
    const Value* position = window.game()->find(coin)->fields.find("playfield");
    expect(position && model::textField(*position, "x") == "0.25" &&
               model::textField(*position, "y") == "0.5",
           "placed where clicked");
    expect(page()->canvas()->dots().size() == 1, "a dot on the picture");
    const std::string next = page()->devices()->currentItem()->data(0, Qt::UserRole + 1).toString().toStdString();
    expect(next != coin, "the next device not placed is chosen");
    // Dragged with the mouse, as a person does it.
    {
        app::PlayfieldCanvas* dragCanvas = page()->canvas();
        dragCanvas->resize(400, 600);
        // Zoomed in and moved a little, as one does to place a dot exactly.
        dragCanvas->setZoom(2.0);
        dragCanvas->pan(QPointF(10, -20));
        const QPointF middle = dragCanvas->toWidget(0.5, 0.5);
        const QPointF from = dragCanvas->toWidget(dragCanvas->dots()[0].x, dragCanvas->dots()[0].y);
        const QPointF to = dragCanvas->toWidget(0.5, 0.5);
        QMouseEvent press(QEvent::MouseButtonPress, from, dragCanvas->mapToGlobal(from), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(dragCanvas, &press);
        QMouseEvent move(QEvent::MouseMove, to, dragCanvas->mapToGlobal(to), Qt::NoButton, Qt::LeftButton,
                         Qt::NoModifier);
        QCoreApplication::sendEvent(dragCanvas, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, to, dragCanvas->mapToGlobal(to), Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(dragCanvas, &release);
        settle();
        position = window.game()->find(coin)->fields.find("playfield");
        expect(position && model::textField(*position, "x") == "0.5" && model::textField(*position, "y") == "0.5",
               "dragged with the mouse: " + (position ? io::writeYaml(*position) : std::string("nothing")));
        // The drop keeps the zoom and the place, not the whole picture again.
        expect(page()->canvas()->zoom() == 2.0,
               "the zoom kept after the drop: " + std::to_string(page()->canvas()->zoom()));
        const QPointF after = page()->canvas()->toWidget(0.5, 0.5);
        expect(std::abs(after.x() - middle.x()) < 0.5 && std::abs(after.y() - middle.y()) < 0.5,
               "and the place kept after the drop");
        page()->canvas()->setZoom(1.0);
    }
    Q_EMIT page()->canvas()->dotMoved(coin, 0.75, 0.125);
    settle();
    position = window.game()->find(coin)->fields.find("playfield");
    expect(model::textField(*position, "x") == "0.75", "moved");
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-playfield.png").string()));
    Q_EMIT page()->canvas()->removeRequested(coin);
    settle();
    expect(!window.game()->find(coin)->fields.find("playfield"), "taken off");
    window.undo();
    settle();
    expect(window.game()->find(coin)->fields.find("playfield") != nullptr, "and back with undo");
    expect(page()->canvas()->dots().size() == 1, "the page shows it again");

    // Markers by what a device is: a switch a square, an opto (on an Opto_16) a diamond, a lamp
    // a dot, a flasher a dot in a ring, a coil a hexagon; the list shows the same beside it.
    {
        using Marker = app::PlayfieldCanvas::Marker;
        const model::Game& game = *window.game();
        auto markerOf = [&window](const std::string& id) {
            return app::PlayfieldPage::markerOf(*window.game(), *window.game()->find(id));
        };
        std::string lamp;
        for (const model::Component* led : game.ofKind(ComponentKind::Led)) {
            if (model::intField(led->fields, "number") == 11) {
                lamp = led->id;
            }
        }
        const std::string knocker = idOf(game, ComponentKind::Output, 7);
        const std::string eos = idOf(game, ComponentKind::Switch, 111);
        expect(markerOf(coin) == Marker::Switch && markerOf(eos) == Marker::Switch, "switches are squares");
        // A matrix switch is an opto by its own field; without it (an older project), a switch.
        model::Component matrixSwitch;
        matrixSwitch.kind = ComponentKind::MatrixSwitch;
        matrixSwitch.fields.set("number", Value::integer(31));
        expect(app::PlayfieldPage::markerOf(game, matrixSwitch) == Marker::Switch,
               "a matrix switch without opto is a switch");
        matrixSwitch.fields.set("opto", Value::boolean(true));
        expect(app::PlayfieldPage::markerOf(game, matrixSwitch) == Marker::Opto,
               "a matrix switch marked opto is an opto");
        expect(markerOf(lamp) == Marker::Lamp && markerOf(knocker) == Marker::Coil, "a lamp, a coil");
        window.applyEdit(edit::setField(game, idOf(game, ComponentKind::Board, 1), "type",
                                        Value::string("Opto_16")));
        window.applyEdit(edit::setField(*window.game(), knocker, "type", Value::string("flasher")));
        window.applyEdit(edit::setField(*window.game(), lamp, "ledRole", Value::string("flasher")));
        settle();
        expect(markerOf(coin) == Marker::Opto, "a switch on an Opto_16 is an opto");
        expect(markerOf(eos) == Marker::Switch, "one on an IO_16_8_1 is not");
        expect(markerOf(knocker) == Marker::Flasher && markerOf(lamp) == Marker::Flasher,
               "a flasher output and a flasher LED are flashers");
        expect(page()->canvas()->dots().size() == 1 && page()->canvas()->dots()[0].marker == Marker::Opto,
               "the placed opto's dot is a diamond");
        page()->setShow(app::PlayfieldPage::Show::Switches);
        expect(!page()->devices()->topLevelItem(0)->icon(0).isNull(), "the list shows the marker");
        auto image = [](Marker marker) {
            return app::PlayfieldCanvas::markerIcon(marker).pixmap(32, 32).toImage();
        };
        expect(image(Marker::Lamp) != image(Marker::Flasher) && image(Marker::Switch) != image(Marker::Opto),
               "a flasher looks unlike a lamp, an opto unlike a switch");
        // The markers side by side, large, on a playfield's dark, for a look.
        QImage strip(5 * 80, 80, QImage::Format_ARGB32);
        strip.fill(QColor(0x30, 0x30, 0x40));
        {
            QPainter painter(&strip);
            int i = 0;
            for (const Marker marker : {Marker::Lamp, Marker::Flasher, Marker::Switch, Marker::Opto, Marker::Coil}) {
                app::PlayfieldCanvas::paintMarker(painter, marker, QPointF(40 + 80 * i++, 40), 24);
            }
        }
        strip.save(QString::fromStdString((std::filesystem::temp_directory_path() / "ppuc-config-markers.png").string()));
        window.undo();
        window.undo();
        window.undo();
        settle();
        expect(markerOf(coin) == Marker::Switch && markerOf(lamp) == Marker::Lamp, "and back with undo");
    }

    // Zoomed in, for reading a scanned page: the point under the pointer stays, a dot keeps its
    // place on the picture, and Fit shows all of it again.
    app::PlayfieldCanvas* canvas = page()->canvas();
    canvas->resize(400, 600);
    const QPointF pointer(150, 250);
    const QPointF under = canvas->toPicture(pointer);
    canvas->zoomAt(3.0, pointer);
    const QPointF after = canvas->toPicture(pointer);
    expect(std::abs(canvas->zoom() - 3.0) < 1e-9 && std::abs(after.x() - under.x()) < 1e-6 &&
               std::abs(after.y() - under.y()) < 1e-6,
           "zoomed in where the pointer is");
    const QPointF dot = canvas->toWidget(canvas->dots()[0].x, canvas->dots()[0].y);
    const QPointF back = canvas->toPicture(dot);
    expect(std::abs(back.x() - canvas->dots()[0].x) < 1e-6, "a dot maps both ways when zoomed");
    canvas->zoomAt(100.0, pointer);
    expect(canvas->zoom() == app::PlayfieldCanvas::kMaxZoom, "no further than the most");
    canvas->setZoom(1.0);
    expect(canvas->zoom() == 1.0 && canvas->toPicture(QPointF(0, 0)) == QPointF(0, 0),
           "Fit shows the whole picture");
    canvas->zoomAt(0.01, pointer);
    expect(canvas->zoom() == app::PlayfieldCanvas::kMinZoom, "smaller, down to the least");
    const QPointF corner = canvas->toWidget(1.0, 1.0);
    expect(corner.x() < 200 && corner.y() < 300, "a smaller picture at the top left");
    canvas->setZoom(1.0);
    expect(canvas->zoom() == 1.0, "Fit makes it larger again");

    // Two LEDs of one lamp: one entry, the number of the original game, the LEDs below it;
    // placing the entry places both, and the grid names the cell.
    std::string shootAgain;
    for (const model::Component* led : window.game()->ofKind(ComponentKind::Led)) {
        if (model::intField(led->fields, "number") == 11) {
            shootAgain = led->id;
        }
    }
    std::string second;
    window.applyEdit(edit::addComponent(*window.game(), ComponentKind::Led,
                                        model::textField(window.game()->find(shootAgain)->fields, "string"),
                                        &second));
    window.applyEdit(edit::setField(*window.game(), second, "number", Value::integer(11)));
    settle();
    page()->setShow(app::PlayfieldPage::Show::Lamps);
    QTreeWidget* tree = page()->devices();
    QTreeWidgetItem* lamp = nullptr;
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        if (tree->topLevelItem(i)->childCount() == 2) {
            lamp = tree->topLevelItem(i);
        }
    }
    expect(lamp && lamp->text(0).startsWith(QStringLiteral("Lamp 11 Shoot Again, LED ")),
           "lamp 11 with its two LEDs below: " + (lamp ? lamp->text(0).toStdString() : std::string()));
    const std::string group = lamp->data(0, Qt::UserRole + 1).toString().toStdString();
    page()->selectDevice(group);
    Q_EMIT page()->canvas()->placeRequested(0.15, 0.05);
    settle();
    for (const std::string& id : {shootAgain, second}) {
        expect(window.game()->find(id)->fields.find("playfield") != nullptr, "both LEDs placed");
    }
    lamp = nullptr;
    for (int i = 0; i < page()->devices()->topLevelItemCount(); ++i) {
        if (page()->devices()->topLevelItem(i)->childCount() == 2) {
            lamp = page()->devices()->topLevelItem(i);
        }
    }
    expect(lamp && lamp->text(0).endsWith(QStringLiteral("·  B2")), "in cell B2: " +
                                                                     (lamp ? lamp->text(0).toStdString() : std::string()));
    expect(std::count_if(page()->canvas()->dots().begin(), page()->canvas()->dots().end(),
                         [&](const app::PlayfieldCanvas::Dot& dot) { return dot.id == group; }) == 1,
           "one dot for the two");
    expect(page()->grid() && page()->canvas()->gridShown() == page()->grid()->isChecked(), "the grid");

    // On a variant's page an LED is under the number the variant gives it.
    {
        const std::string variantId = runtime::variants(*window.game()).front()->id;
        Value own = Value::list();
        own.items().push_back(Value::string(variantId));
        window.applyEdit(edit::setField(*window.game(), second, "variantNumber", Value::integer(111)));
        window.applyEdit(edit::setField(*window.game(), second, "numberVariants", own));
        app::PlayfieldPage variantPage(window.game(), [&window](edit::Command command) {
            window.applyEdit(std::move(command));
        }, nullptr, variantId);
        variantPage.setShow(app::PlayfieldPage::Show::Lamps);
        QStringList entries;
        for (int i = 0; i < variantPage.devices()->topLevelItemCount(); ++i) {
            entries << variantPage.devices()->topLevelItem(i)->text(0);
        }
        expect(std::any_of(entries.begin(), entries.end(),
                           [](const QString& e) { return e.startsWith(QStringLiteral("Lamp 111 ")); }) &&
                   std::any_of(entries.begin(), entries.end(),
                               [](const QString& e) { return e.startsWith(QStringLiteral("Lamp 11 Shoot Again")); }),
               "lamp 111 apart from 11 on the variant's page: " + entries.join(QStringLiteral(" | ")).toStdString());
        page()->setShow(app::PlayfieldPage::Show::Lamps);
        bool together = false;
        for (int i = 0; i < page()->devices()->topLevelItemCount(); ++i) {
            together = together || page()->devices()->topLevelItem(i)->childCount() == 2;
        }
        expect(together, "the machine's page keeps both under lamp 11");
    }

    // A document of the project, on Manual and Sources.
    window.selectPage("sources");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* sources = window.editor()->findChild<app::SourcesPage*>();
    expect(sources != nullptr, "the page Manual and Sources");
    const std::filesystem::path pdf = folder.path() / "Manual.pdf";
    expect(io::writeTextFile(pdf, "%PDF"), "a manual");
    expect(sources->addDocument(pdf), "added");
    settle();
    expect(hasAsset(*window.game(), std::string(model::kProjectMediaFolder) + "manuals/Manual.pdf"),
           "as a project document");
}

// The original manual and the rule sheets, tips and strategies: in the project, never in the
// game folder; the overview asks for the manual until there is one.
// The wheel over a field that has not the focus scrolls the page; once the
// field has it, the wheel changes its value.
void testWheelGuard()
{
    app::installWheelGuard();
    QScrollArea area;
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* spin = new QSpinBox;
    spin->setRange(0, 100);
    spin->setValue(50);
    auto* combo = new QComboBox;
    combo->addItems({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")});
    combo->setCurrentIndex(1);
    layout->addWidget(spin);
    layout->addWidget(combo);
    layout->addSpacing(3000);
    area.setWidget(page);
    area.resize(300, 200);
    area.show();
    settle();
    // Returns whether the field took the event. Qt hands a wheel event that
    // nobody took on to the parents (the page, which scrolls) only when it
    // came from the system, not from sendEvent; that it was not taken is what
    // can be seen here.
    const auto wheel = [](QWidget* target) {
        const QPointF at(target->width() / 2.0, target->height() / 2.0);
        QWheelEvent event(at, target->mapToGlobal(at), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(target, &event);
        return event.isAccepted();
    };
    expect(spin->focusPolicy() == Qt::StrongFocus, "a number box takes no focus from the wheel");
    // The window gives its first field the focus when it opens; the page has it here.
    area.setFocus();
    settle();
    const bool spinTook = wheel(spin);
    const bool comboTook = wheel(combo);
    expect(spin->value() == 50 && combo->currentIndex() == 1,
           "the wheel does not change a field without the focus");
    expect(!spinTook && !comboTook, "it goes on to the page, which scrolls");
    spin->setFocus();
    settle();
    if (spin->hasFocus()) {
        wheel(spin);
        expect(spin->value() != 50, "with the focus, the wheel changes the field");
    }
}

// File -> Convert PUP Pack for a Machine: the plan follows the windows chosen, and a folder
// converted before brings its windows back.
void testPupConvertDialog()
{
    test::TemporaryFolder folder;
    const std::filesystem::path pack = folder.path() / "pack";
    std::filesystem::create_directories(pack / "bg");
    std::filesystem::create_directories(pack / "top");
    std::filesystem::create_directories(folder.path() / "before");
    expect(io::writeTextFile(pack / "screens.pup",
                             "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,"
                             "CustomPos\n0,Topper,top,,0,Show,100,\n2,Backglass,bg,,0,Show,"
                             "100,\n") &&
               io::writeTextFile(pack / "playlists.pup",
                                 "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\n"
                                 "0,top,,0,0,100,1\n2,bg,,0,0,100,1\n") &&
               io::writeTextFile(pack / "bg" / "a.mp4", "video") &&
               io::writeTextFile(pack / "top" / "t.mp4", "video"),
           "a pack with a backglass and a topper");

    app::PupConvertDialog dialog;
    expect(dialog.planText().contains(QLatin1String("Choose the PUP pack")),
           "without a pack it asks for one");
    dialog.setSource(QString::fromStdString(io::utf8FromPath(pack)));
    expect(dialog.planText().contains(QLatin1String("Screen 2 (Backglass) in the Backglass: 1920 x 1080")) &&
               dialog.planText().contains(QLatin1String("Switched off: screen 0")) &&
               dialog.planText().contains(QLatin1String("1 videos to convert")),
           "the backglass alone at 1920 x 1080, the topper switched off");

    runtime::PupLayout layout = dialog.pupLayout();
    layout.topper = {true, 1920, 480};
    dialog.setPupLayout(layout);
    expect(dialog.planText().contains(QLatin1String("Screen 0 (Topper) in the Topper: 1920 x 480")) &&
               dialog.planText().contains(QLatin1String("2 videos to convert")),
           "with the topper both are converted");

    // The list of videos: what each becomes before anything runs, then its outcome, checked off.
    expect(dialog.videoRows() ==
               QStringList({QStringLiteral("[ ] bg/a.mp4 |  | HEVC 1920 x 1080 | 2 | to do"),
                            QStringLiteral("[ ] top/t.mp4 |  | HEVC 1920 x 480 | 0 | to do")}),
           "each video with the size it gets and the screen that plays it: " +
               dialog.videoRows().join(QLatin1Char('\n')).toStdString());
    runtime::PupConvertProgress step;
    step.total = 2;
    step.file = "bg/a.mp4";
    dialog.showProgress(step);
    expect(dialog.videoRows()[0].endsWith(QLatin1String("running...")), "the video being encoded");
    step.state = runtime::PupFileState::Converted;
    step.source = runtime::PupMediaInfo{};
    step.source->video = true;
    step.source->codec = "h264";
    step.source->width = 1280;
    step.source->height = 720;
    step.sourceBytes = 3 * 1024 * 1024;
    step.resultBytes = 1024 * 1024;
    dialog.showProgress(step);
    const QString row = dialog.videoRows()[0];
    expect(row.startsWith(QLatin1String("[x] bg/a.mp4 | H.264 1280 x 720, 3")) &&
               row.contains(QLatin1String("| HEVC 1920 x 1080, 1")) &&
               row.endsWith(QLatin1String("| converted")),
           "checked off with codec, picture size and file size of both: " + row.toStdString());
    step.file = "top/t.mp4";
    step.state = runtime::PupFileState::Failed;
    step.message = "Invalid data";
    dialog.showProgress(step);
    expect(dialog.videoRows()[1].startsWith(QLatin1String("[ ]")) &&
               dialog.videoRows()[1].endsWith(QLatin1String("failed: Invalid data")),
           "a failed one stays unchecked and says why");
    dialog.findChild<QTabWidget*>()->setCurrentIndex(1);
    dialog.show();
    settle();
    dialog.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-pup-videos.png").string()));
    dialog.setFullscreen(false);
    expect(dialog.videoRows()[0] == row, "the same plan keeps the check marks");
    dialog.setSound(false);
    expect(dialog.dmdIniText().contains(QLatin1String("Sound = 0")) &&
               !dialog.dmdIniText().contains(QLatin1String("[Sound]")),
           "without the pack's sound only PUP is silent");

    const std::filesystem::path before = folder.path() / "before";
    runtime::PupLayout converted;
    converted.backglass = {true, 1280, 1024};
    expect(io::writeTextFile(before / runtime::kPupScreensIni,
                             runtime::writePupScreensIni(converted)),
           "a pack converted before");
    dialog.setTarget(QString::fromStdString(io::utf8FromPath(before)));
    expect(!dialog.pupLayout().topper.shown && dialog.pupLayout().backglass.width == 1280 &&
               dialog.pupLayout().backglass.height == 1024,
           "its windows come back with the folder");
    expect(dialog.pupLayout().codec == runtime::PupCodec::Hevc, "HEVC, for a Pi 4 or 5");
    auto* codec = dialog.findChild<QComboBox*>(QStringLiteral("pupCodec"));
    expect(codec && codec->count() == 2, "the machine's Pi can be chosen");
    codec->setCurrentIndex(1);
    expect(dialog.pupLayout().codec == runtime::PupCodec::H264, "H.264 for a Pi 3 or Zero 2 W");
    expect(!dialog.converting(), "nothing is converted before Convert");

    // A tool of its own: in the Tools menu, there and enabled without a project.
    app::MainWindow window;
    const QMenu* tools = window.findChild<QMenu*>(QStringLiteral("toolsMenu"));
    // One list: actions() returns a new one with every call, so begin() and end() of two calls
    // do not belong together.
    const QList<QAction*> entries = tools ? tools->actions() : QList<QAction*>();
    std::string seen = tools ? "" : "no Tools menu";
    bool offered = false;
    for (const QAction* a : entries) {
        offered = offered ||
                  (a->objectName() == QLatin1String("convertPupPack") && a->isEnabled());
        seen += " [" + a->text().toStdString() + (a->isEnabled() ? "" : ", disabled") + "]";
    }
    expect(offered, "Tools offers the PUP conversion without a project open:" + seen);
}

void testPupConvertDialogDownload()
{
    // A pack as it is downloaded: the media pack without PuPCapture, its sibling with it, two
    // layout options with a batch file each.
    test::TemporaryFolder folder;
    const std::filesystem::path zipFile = folder.path() / "GB.zip";
    {
        io::ZipWriter zip(zipFile);
        const std::string screens = "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,"
                                    "Priority,CustomPos\n2,Backglass,bg,,0,ForceBack,100,\n"
                                    "11,Main,main,,0,Show,100,\"2,10,10,80,60\"\n"
                                    "13,Side,side,,0,Show,100,\"2,0,80,10,10\"\n"
                                    "0,Topper,top,,0,Show,100,\n";
        const std::string noTopper = "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,"
                                     "Priority,CustomPos\n2,Backglass,bg,,0,ForceBack,100,\n"
                                     "11,Main,main,,0,Show,100,\"2,10,10,80,60\"\n"
                                     "13,Side,side,,0,Show,100,\"2,0,80,10,10\"\n"
                                     "0,Topper,top,,0,Off,100,\n";
        const std::string playlists = "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,"
                                      "Priority\n2,bg,,0,0,100,1\n11,main,,0,0,100,1\n"
                                      "13,side,,0,0,100,1\n0,top,,0,0,100,1\n";
        expect(zip.add("GB/rom_1/screens.pup", screens) &&
                   zip.add("GB/rom_1/PuPCapture/1.bmp", "capture") &&
                   zip.add("GB/rom_1b2s/screens.pup", screens) &&
                   zip.add("GB/rom_1b2s/playlists.pup", playlists) &&
                   zip.add("GB/rom_1b2s/bg/b.mp4", "v") && zip.add("GB/rom_1b2s/main/m.mp4", "v") &&
                   zip.add("GB/rom_1b2s/side/s.mp4", "v") && zip.add("GB/rom_1b2s/top/t.mp4", "v") &&
                   zip.add("GB/rom_1b2s/Option 1.bat",
                           "xcopy /y \"PuP-Pack_Options\\Option 1 - Separate\\*.pup\"\n") &&
                   zip.add("GB/rom_1b2s/Option 2.bat",
                           "xcopy /y \"PuP-Pack_Options\\Option 2 - No Topper\\*.pup\"\n"
                           "del bg\\b.mp4\n") &&
                   zip.add("GB/rom_1b2s/PuP-Pack_Options/Option 1 - Separate/screens.pup",
                           screens) &&
                   zip.add("GB/rom_1b2s/PuP-Pack_Options/Option 2 - No Topper/screens.pup",
                           noTopper) &&
                   zip.add("GB/readme.txt", "Windows steps") && zip.finish(),
               "a downloaded pack");
    }

    app::PupConvertDialog dialog;
    dialog.setSource(QString::fromStdString(io::utf8FromPath(zipFile)));
    expect(dialog.sourceText().contains(QLatin1String("rom_1b2s")) &&
               dialog.sourceText().contains(QLatin1String("PuPCapture")) &&
               dialog.sourceText().contains(QLatin1String("del bg\\b.mp4")),
           "the media pack is found, PuPCapture comes from its sibling, a line the import does "
           "not apply is shown");
    expect(dialog.packName() == QLatin1String("rom_1"), "the name without b2s");
    dialog.show();
    settle();
    dialog.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-pup-import.png").string()));
    expect(dialog.sourceText().contains(QLatin1String("The pack: rom_1b2s")),
           "the pack is named by its folder");
    expect(dialog.optionNames().size() == 2 &&
               dialog.optionNames()[0].contains(QLatin1String("Backglass, Topper")) &&
               dialog.optionNames()[1].contains(QLatin1String("No Topper (Backglass)")),
           "the options with the windows each needs");

    dialog.setOption(1);
    expect(dialog.planText().contains(QLatin1String("Screen 11 (Main) in the Backglass: 1536 x 648")) &&
               dialog.planText().contains(QLatin1String("Screen 13 (Side) in the Backglass")),
           "the option's layout: the main video in the frame");
    dialog.setFullscreen(true, runtime::PupFit::Fit);
    expect(dialog.planText().contains(
               QLatin1String("Screen 11 (Main) in the Backglass: 1920 x 1080, full screen")) &&
               !dialog.planText().contains(QLatin1String("Screen 13 (Side) in the Backglass")),
           "full screen: the main video fills the window, the frame's screen goes");
    expect(dialog.pupLayout().fullscreen == std::set<std::string>{"11"} &&
               dialog.pupLayout().fullscreenFit == runtime::PupFit::Fit,
           "the layout carries the main screen and the fit");

    // The overlay: none in this pack, one of the user's own over the backglass.
    dialog.setFullscreen(false);
    const auto backglass = runtime::PupWindow::Backglass;
    expect(dialog.overlayNames(backglass) ==
               QStringList({QStringLiteral("The pack has no overlay here"),
                            QStringLiteral("No overlay"), QStringLiteral("Own picture...")}),
           "a pack without overlays offers none and a picture of one's own");
    expect(!dialog.addOwnOverlay(backglass, QString::fromStdString(io::utf8FromPath(zipFile))) &&
               !dialog.pupLayout().backglass.overlay,
           "a file that is no PNG is refused");
    QImage frame(192, 108, QImage::Format_ARGB32);
    frame.fill(Qt::black);
    for (int y = 11; y < 60; ++y) {
        for (int x = 20; x < 172; ++x) {
            frame.setPixelColor(x, y, Qt::transparent);
        }
    }
    const QString png =
        QString::fromStdString(io::utf8FromPath(folder.path() / "my frame.png"));
    expect(frame.save(png) && dialog.addOwnOverlay(backglass, png) &&
               dialog.pupLayout().backglass.overlay == std::string("PuPOverlays/my frame.png"),
           "a PNG of one's own is chosen");
    expect(dialog.overlayNames(backglass).contains(QStringLiteral("my frame.png (own)")) &&
               dialog.overlayNames(runtime::PupWindow::Topper)
                   .contains(QStringLiteral("my frame.png (own)")),
           "and offered for every window");
    expect(dialog.planText().contains(QLatin1String("Overlay of the Backglass: my frame.png")) &&
               dialog.planText().contains(QLatin1String("% of screen 11 (Main)")),
           "the plan says how much of the main video it hides");
    dialog.setOption(0);
    expect(dialog.pupLayout().backglass.overlay == std::string("PuPOverlays/my frame.png"),
           "it stays chosen with another layout option");
    dialog.setOverlay(backglass, std::string());
    expect(!dialog.planText().contains(QLatin1String("Overlay of the")), "none again");

    expect(dialog.dmdIniText().contains(QLatin1String("Triggers = auto")),
           "ppuc-dmd.ini's lines, the triggers automatic by default");
    expect(!dialog.dmdIniText().contains(QLatin1String("Sound")),
           "the pack plays its sound by default");
    dialog.setSound(false);
    expect(dialog.dmdIniText().contains(QLatin1String("Triggers = auto\nSound = 0")),
           "without sound ppuc-dmd.ini switches it off");
}

void testSources()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const auto shown = [&]() -> app::SourcesPage* {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return window.editor()->findChild<app::SourcesPage*>();
    };
    window.selectPage("overview");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->findChild<QLabel*>(QStringLiteral("manualHint")) != nullptr,
           "the overview asks for the original manual");

    window.selectPage("sources");
    settle();
    expect(window.editor()->shownPage() == "sources" && shown(), "the machine has the page");
    test::TemporaryFolder folder;
    const std::filesystem::path scan = folder.path() / "Operations Manual.pdf";
    expect(io::writeTextFile(scan, "%PDF-1.4"), "a scan");
    expect(shown()->addSourceFile(model::SourceKind::Manual, scan), "added as the manual");
    settle();
    shown()->addSourceLink(model::SourceKind::Strategy, QStringLiteral("Pinball Primer"),
                           QStringLiteral("https://pinballprimer.github.io/"));
    settle();
    std::vector<model::Source> list = model::sources(*window.game());
    expect(list.size() == 2 && list[0].kind == model::SourceKind::Manual && list[0].tag == "M1" &&
               list[0].title == "Operations Manual" &&
               list[0].file == "project/media/manuals/Operations Manual.pdf" &&
               list[1].kind == model::SourceKind::Strategy && list[1].tag == "R1" &&
               list[1].url == "https://pinballprimer.github.io/",
           "a manual M1 with its file, a strategy guide R1 with its link");
    expect(hasAsset(*window.game(), list[0].file) && model::hasOriginalManual(*window.game()),
           "the scan is a document of the project");
    expect(shown()->manualTable()->rowCount() == 1 && shown()->sourceTable()->rowCount() == 1 &&
               shown()->documentList()->count() == 0,
           "each in its table, not among the other documents");

    // Edited in place: a note and the kind.
    QTableWidget* table = shown()->sourceTable();
    table->item(0, 5)->setText(QStringLiteral("Values for nearly everything"));
    auto* kind = qobject_cast<QComboBox*>(table->cellWidget(0, 1));
    expect(kind != nullptr, "the kind is chosen");
    kind->setCurrentIndex(kind->findData(static_cast<int>(model::SourceKind::RuleSheet)));
    settle();
    list = model::sources(*window.game());
    expect(list[1].note == "Values for nearly everything" &&
               list[1].kind == model::SourceKind::RuleSheet,
           "the note and the kind are kept");

    // A file of this computer is linked, not copied: a scan too big or not free to share.
    const std::size_t assetsBefore = window.game()->assets().size();
    shown()->linkLocalFile(model::SourceKind::Manual,
                           QString::fromStdString(io::utf8FromPath(scan)));
    settle();
    list = model::sources(*window.game());
    expect(list.size() == 3 && list[2].tag == "M2" && list[2].file.empty() &&
               list[2].url.rfind("file:", 0) == 0 &&
               QFileInfo(app::SourcesPage::localPath(list[2].url)) == QFileInfo(
                   QString::fromStdString(io::utf8FromPath(scan))) &&
               window.game()->assets().size() == assetsBefore,
           "a linked manual M2: a file: link, nothing copied into the project");
    expect(app::SourcesPage::localPath("https://example.org/manual.pdf").isEmpty() &&
               !app::SourcesPage::localPath("/Users/me/Manual.pdf").isEmpty() &&
               !app::SourcesPage::localPath("~/Manual.pdf").isEmpty() &&
               app::SourcesPage::localPath("manual.pdf").isEmpty(),
           "a path typed as the link opens as a local file too, a web link does not");
    shown()->removeSource(2);
    settle();

    // The library says what a document is.
    bool manualInLibrary = false;
    for (const runtime::LibraryEntry& entry : runtime::library(*window.game())) {
        manualInLibrary = manualInLibrary || (entry.role == runtime::AssetRole::Manual &&
                                              entry.usedBy == std::vector<std::string>{
                                                                  "Operations Manual"});
    }
    expect(manualInLibrary, "the library knows the original manual");

    // Removing the manual takes its file along, and the overview asks again.
    shown()->removeSource(0);
    settle();
    expect(model::sources(*window.game()).size() == 1 &&
               !hasAsset(*window.game(), "project/media/manuals/Operations Manual.pdf") &&
               !model::hasOriginalManual(*window.game()),
           "the manual and its scan are gone");
    window.undo();
    settle();
    expect(model::hasOriginalManual(*window.game()) &&
               hasAsset(*window.game(), "project/media/manuals/Operations Manual.pdf"),
           "and back with undo");
}

void testHandbook()
{
    // Every chapter of handbook/en is in the window, by its heading.
    const QStringList chapters = app::HandbookWindow::chapters();
    int onDisk = 0;
    for (const auto& entry : std::filesystem::directory_iterator(
             std::filesystem::path(PPUC_CONFIG_FIXTURES_DIR) / ".." / ".." / "handbook" / "en")) {
        onDisk += entry.path().extension() == ".md" && entry.path().filename() != "README.md";
    }
    expect(chapters.size() == onDisk && onDisk >= 10, "every chapter is built in");
    // Every language has the chapters English has, by the same file names, each with a title.
    const std::filesystem::path handbookRoot =
        std::filesystem::path(PPUC_CONFIG_FIXTURES_DIR) / ".." / ".." / "handbook";
    for (const auto& language : std::filesystem::directory_iterator(handbookRoot)) {
        if (!language.is_directory() || language.path().filename() == "en") {
            continue;
        }
        for (const QString& chapter : chapters) {
            const std::filesystem::path file = language.path() / chapter.toStdString();
            const std::optional<std::string> text = io::readTextFile(file);
            expect(text && text->rfind("# ", 0) == 0,
                   "the " + language.path().filename().string() + " handbook has " +
                       chapter.toStdString() + ", with a title");
        }
    }

    expect(app::HandbookWindow::chapterTitle(QStringLiteral("08-rules.md")) == QLatin1String("Rules"),
           "titled by its heading");

    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    // F1 opens the chapter about what is shown.
    window.selectTable(ComponentKind::Switch);
    settle();
    expect(window.contextChapter() == QLatin1String("12-tables.md"), "tables");
    window.selectComponent(window.game()->ofKind(ComponentKind::Rule).front()->id);
    settle();
    expect(window.contextChapter() == QLatin1String("08-rules.md"), "rules");
    window.selectPage("playfield");
    settle();
    expect(window.contextChapter() == QLatin1String("06-playfield.md"), "the playfield");
    window.selectPage("display");
    settle();
    expect(window.contextChapter() == QLatin1String("04-machine.md"), "a machine's page");
    window.selectPage("packs");
    settle();
    expect(window.contextChapter() == QLatin1String("07-games.md"), "a variant's page");
    window.selectPage("overview");
    settle();
    expect(window.contextChapter() == QLatin1String("01-getting-started.md"), "the overview");
    window.selectPage("playfield");
    settle();
    window.showHandbook();
    settle();
    app::HandbookWindow* handbook = window.handbook();
    expect(handbook && handbook->isVisible() &&
               handbook->shownChapter() == QLatin1String("06-playfield.md") &&
               handbook->text()->toPlainText().contains(QLatin1String("Placing")),
           "the handbook opens at it");

    // A link to another chapter stays in the window.
    handbook->showChapter(QStringLiteral("03-editing.md"));
    Q_EMIT handbook->text()->anchorClicked(QUrl(QStringLiteral("08-rules.md")));
    expect(handbook->shownChapter() == QLatin1String("08-rules.md"), "links between chapters");
    handbook->grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-handbook.png").string()));

    // The search keeps the chapters that have the words.
    handbook->search(QStringLiteral("Free ports"));
    int shown = 0;
    for (int i = 0; i < handbook->chapterList()->count(); ++i) {
        shown += handbook->chapterList()->item(i)->isHidden() ? 0 : 1;
    }
    expect(shown == 1 && handbook->shownChapter() == QLatin1String("05-wiring.md"),
           "the search finds the wiring chapter");
    handbook->search(QString());
    expect(!handbook->chapterList()->item(0)->isHidden(), "and shows all again");
}

void testOldFeatures()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();

    // Names on the Game Without ROM page, which a custom game has: typed as numbers, kept as
    // references.
    const std::string variant = runtime::variants(*window.game()).front()->id;
    window.applyEdit(edit::setField(*window.game(), variant, "ini.Game.Engine",
                                    value::Value::string("script")));
    settle();
    window.selectPage("emGame");
    settle();
    auto* names = window.editor()->findChild<QTableWidget*>(QStringLiteral("emNames"));
    expect(names != nullptr, "the names table");
    QPushButton* addName = nullptr;
    for (QPushButton* button : window.editor()->findChildren<QPushButton*>()) {
        if (button->text() == QLatin1String("Add Name") && !button->isHidden()) {
            addName = button;
        }
    }
    expect(addName != nullptr, "Add Name");
    addName->click();
    settle();
    names = window.editor()->findChild<QTableWidget*>(QStringLiteral("emNames"));
    names->item(names->rowCount() - 1, 1)->setText(QStringLiteral("knocker"));
    names->item(names->rowCount() - 1, 2)->setText(QStringLiteral("7"));
    settle();
    const Value* knocker = test::settingAt(*window.game(),
                                          "gameYaml.emGame.names.coils.knocker");
    expect(knocker && knocker->isString() &&
               window.game()->find(knocker->text())->kind == ComponentKind::Output,
           "the knocker's name names output 7");

    // A GI run on the string, segment LEDs, the LED table's tools.
    const std::string string = window.game()->ofKind(ComponentKind::LedString).front()->id;
    edit::LedRun run;
    run.first = 1;
    run.last = 8;
    run.number = 2;
    expect(window.addLedRun(string, run), "a GI run");
    settle();
    expect(window.game()->childrenOf(string, ComponentKind::Led).size() == 9, "eight GI LEDs");
    expect(!window.addLedRun(string, run), "not twice on the same positions");
    window.selectComponent(string);
    settle();
    auto* segments = field<QLineEdit>(window, "segments");
    // Typed from 1: positions 9 to 12 as io-boards.yaml counts them.
    segments->setText(QStringLiteral("1: 10-13"));
    Q_EMIT segments->textEdited(segments->text());
    settle();
    expect(window.game()->childrenOf(string, ComponentKind::Led).size() == 13,
           "a segment LED at each of 9 to 12, with the segment");

    window.selectTable(ComponentKind::Led);
    settle();
    app::TableEditor& table = *window.tableEditor();
    std::vector<std::string> gis;
    for (const Component* led : window.game()->childrenOf(string, ComponentKind::Led)) {
        if (model::textField(led->fields, "ledRole") == "gi") {
            gis.push_back(led->id);
        }
    }
    table.selectIds(gis);
    expect(table.shiftSelected(10), "the GI LEDs shift along the string");
    settle();
    expect(model::intField(window.game()->find(gis.front())->fields, "ledNumber") == 11,
           "from 1 to 11");
    // The form counts from 1; the project and io-boards.yaml from 0.
    window.selectComponent(gis.front());
    settle();
    auto* position = field<QSpinBox>(window, "ledNumber");
    expect(position->value() == 12 && position->minimum() <= 1,
           "position 11 of io-boards.yaml is shown as 12");
    position->setValue(15);
    settle();
    expect(model::intField(window.game()->find(gis.front())->fields, "ledNumber") == 14,
           "15 in the form is 14 in the project");
    window.undo();
    settle();
    window.selectTable(ComponentKind::Led);
    settle();
    const auto kinds = table.ledKinds();
    expect(!kinds.empty() && kinds.back().second == 8, "eight LEDs of no kind among the selected");

    // The rules in a new order.
    const std::string added = window.addComponent(ComponentKind::Rule, window.game()->game().id);
    const std::string first = window.game()->ofKind(ComponentKind::Rule).front()->id;
    window.orderComponents({added, first});
    settle();
    expect(fieldOf(*window.game(), added, "weight") < fieldOf(*window.game(), first, "weight"),
           "the new rule first");
}

// The handbook's "Hello World With One Board": its steps in the window make examples/hello-world,
// and its Lua is that example's rule, in every language.
void testHelloWorldTutorial()
{
    const std::filesystem::path root =
        std::filesystem::path(PPUC_CONFIG_FIXTURES_DIR) / ".." / "..";
    const std::filesystem::path example = root / "examples" / "hello-world";
    const std::optional<std::string> rule =
        io::readTextFile(example / "rules" / "0000-hello-world.lua");
    expect(rule.has_value(), "the example has its rule");
    for (const char* language : {"en", "de"}) {
        const std::optional<std::string> chapter =
            io::readTextFile(root / "handbook" / language / "17-hello-world.md");
        expect(chapter && rule && chapter->find("```lua\n" + *rule + "```") != std::string::npos,
               std::string("the chapter has the example's rule: ") + language);
    }

    app::MainWindow window;
    window.newProjectOf(app::MainWindow::NewPath::CustomGame);
    settle();
    const auto set = [&window](const std::string& id, const char* key, value::Value value) {
        window.applyEdit(edit::setField(*window.game(), id, key, std::move(value)));
    };
    const auto text = [](const char* words) { return value::Value::string(words); };

    const std::string board = window.addComponent(ComponentKind::Board, window.game()->game().id);
    set(board, "description", text("My first board"));
    const std::string button = window.addComponent(ComponentKind::Switch, board);
    set(button, "description", text("Button"));
    set(button, "button", value::Value::boolean(true));
    const std::string string = window.addComponent(ComponentKind::LedString, board);
    set(string, "description", text("LEDs"));
    set(string, "amount", value::Value::integer(8));
    const std::string led = window.addComponent(ComponentKind::Led, string);
    set(led, "description", text("Hello"));
    set(led, "color", text("00FF00"));
    const std::string trough = window.addComponent(ComponentKind::Switch, board);
    set(trough, "description", text("Trough (not connected)"));
    const std::string kicker = window.addComponent(ComponentKind::Output, board);
    set(kicker, "description", text("Trough kicker (not connected)"));

    const std::string variant = runtime::variants(*window.game()).front()->id;
    set(variant, "gameYaml.emGame.startSwitch", value::Value::string(button));
    value::Value places = value::Value::list();
    places.push(value::Value::string(trough));
    set(variant, "gameYaml.emGame.trough.switches", std::move(places));
    set(variant, "gameYaml.emGame.trough.kickCoil", value::Value::string(kicker));

    const std::string lua = window.addRule(variant, runtime::kRuleGame);
    set(lua, "title", text("Hello World"));
    window.applyEdit(edit::setAttachment(*window.game(), lua, "lua", rule.value_or("")));
    settle();
    QStringList issues;
    for (int i = 0; i < window.issueList()->count(); ++i) {
        issues << window.issueList()->item(i)->text();
    }
    expect(issues.isEmpty(), "the finished project has no issues: " +
                                 issues.join(QStringLiteral("; ")).toStdString());

    const runtime::ImportResult imported = runtime::importGameFolder(example);
    expect(imported.game && imported.messages.empty(), "the example imports");
    if (!imported.game) {
        return;
    }
    const auto files = [](const model::Game& game) {
        std::map<std::string, std::string> result;
        for (const runtime::GeneratedFile& file : runtime::generateRuntimePart(game).files) {
            // Without the YAML's comments: they name the project.
            std::istringstream lines(file.bytes);
            for (std::string line; std::getline(lines, line);) {
                if (line.rfind("# ", 0) != 0) {
                    result[file.path] += line + "\n";
                }
            }
        }
        return result;
    };
    const auto made = files(*window.game());
    const auto expected = files(*imported.game);
    expect(made.size() == expected.size(), "the same files as the example");
    for (const auto& [path, content] : expected) {
        const auto found = made.find(path);
        expect(found != made.end() && found->second == content,
               "the steps make the example's " + path + ":\n" +
                   (found == made.end() ? std::string("(missing)") : found->second));
    }
}

void testWizard()
{
    app::WizardDialog wizard;
    expect(wizard.prompt().contains(QLatin1String("EXAMPLE OF THE SHAPE")), "the prompt");
    // Not JSON yet: the errors say so, nothing is built.
    wizard.setJson(QStringLiteral("{ \"switches\": 3 }"));
    expect(!wizard.preview() && !wizard.errors().isEmpty(), "bad device data is refused");
    // The prompt's own example, with a switch location page.
    const QString prompt = wizard.prompt();
    const qsizetype start = prompt.indexOf(QLatin1String("EXAMPLE OF THE SHAPE\n\n"));
    wizard.setJson(prompt.mid(start + QStringLiteral("EXAMPLE OF THE SHAPE\n\n").size()));
    test::TemporaryFolder folder;
    QImage page(200, 300, QImage::Format_RGB32);
    page.fill(Qt::white);
    const std::filesystem::path file = folder.path() / "switch-page.png";
    expect(page.save(QString::fromStdString(file.string())), "a location page");
    wizard.setLocationPage("switches", file);
    expect(wizard.preview(), "the example is read: " + wizard.errors().join(QLatin1Char('\n')).toStdString());
    wizard.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-wizard.png").string()));
    std::optional<model::Game> game = wizard.takeGame();
    expect(game && game->title() == "Dirty Harry" && !game->ofKind(ComponentKind::Board).empty(),
           "Dirty Harry with its boards");
    expect(wizard::locationCorners(*game, "switches").has_value(),
           "the switch page with its corners");

    // In the window: the playfield page draws the positions through the page's corners.
    app::MainWindow window;
    test::TemporaryFolder saved;
    expect(project::saveProject(*game, saved.path() / "dh.ppuc", {}).ok, "saved");
    expect(window.openPath(QString::fromStdString((saved.path() / "dh.ppuc").string())), "opened");
    settle();
    window.selectPage("playfield");
    settle();
    app::PlayfieldPage* playfield = nullptr;
    for (app::PlayfieldPage* candidate : window.editor()->findChildren<app::PlayfieldPage*>()) {
        if (!candidate->isHidden() && !candidate->parentWidget()->isHidden()) {
            playfield = candidate;
        }
    }
    expect(playfield != nullptr, "the playfield page");
    playfield->setShow(app::PlayfieldPage::Show::Switches);
    const auto corners = *wizard::locationCorners(*window.game(), "switches");
    // Switch 11 (Gun Handle Trigger) is at playfield (0.5, 0.3) in the example.
    const wizard::Point expected = wizard::playfieldToImage(corners, {0.5, 0.3});
    bool drawn = false;
    for (const app::PlayfieldCanvas::Dot& dot : playfield->canvas()->dots()) {
        drawn = drawn || (std::abs(dot.x - expected.x) < 1e-3 && std::abs(dot.y - expected.y) < 1e-3);
    }
    expect(drawn, "switch 11 drawn where the corners put playfield (0.5, 0.3)");

    // Setting corners: four clicks, then positions map through them.
    playfield->startSettingCorners();
    for (const auto& [x, y] : {std::pair{0.1, 0.9}, std::pair{0.9, 0.9}, std::pair{0.9, 0.1},
                               std::pair{0.1, 0.1}}) {
        Q_EMIT playfield->canvas()->placeRequested(x, y);
    }
    settle();
    const auto set = wizard::locationCorners(*window.game(), "switches");
    expect(set && std::abs(set->farLeft.x - 0.1) < 1e-6 && std::abs(set->flipperRight.y - 0.9) < 1e-6,
           "the corners clicked are stored");
}

void testGerman()
{
    // The German translation is built in, and covers the window, the form's labels and help.
    QTranslator german;
    expect(german.load(QStringLiteral("configtool_de"), QStringLiteral(":/i18n")),
           "the German translation is built in");
    expect(german.translate("ppucconfig::app::MainWindow", "&File") == QLatin1String("&Datei"),
           "the menus");
    expect(german.translate("ppucconfig::app::ComponentEditor", "Debounce (ms)") ==
               QLatin1String("Entprellen (ms)"),
           "the field labels, in the context they are looked up in");
    expect(!german.translate("ppucconfig::app::ComponentEditor", "Pulsed by ppuc's ball search.")
                .isEmpty(),
           "the field help");
    QApplication::installTranslator(&german);
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    bool menu = false;
    for (QAction* action : window.menuBar()->actions()) {
        menu = menu || action->text() == QLatin1String("&Datei");
    }
    expect(menu, "the window shows the German menu");
    window.selectComponent(idOf(*window.game(), ComponentKind::Switch, 22));
    settle();
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-german.png").string()));
    QApplication::removeTranslator(&german);
}

// What the core writes (text/Message.h) is shown in the language of the user interface: an
// issue, an undo label, the wizard's errors. The core itself stays English.
void testGermanCoreTexts()
{
    QTranslator german;
    expect(german.load(QStringLiteral("configtool_de"), QStringLiteral(":/i18n")),
           "the German translation is built in");
    QApplication::installTranslator(&german);
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
               "the window opens the minimal game");
        settle();
        window.selectComponent(idOf(*window.game(), ComponentKind::Output, 45));
        settle();
        field<QSpinBox>(window, "maxPulseTime")->setValue(0);
        settle();
        expect(issueListed(window, QStringLiteral("eine Flipper-Leistungswicklung braucht eine "
                                                  "maximale Pulszeit von 1 bis 40 ms")),
               "the issue list shows the issue in German, its numbers filled in");
        bool english = false;
        for (const validate::Issue& issue : validate::validate(*window.game())) {
            english = english || issue.message.rfind("a flipper power winding needs", 0) == 0;
        }
        expect(english, "the core's own text stays English");
        bool undo = false;
        for (const QAction* action : window.findChildren<QAction*>()) {
            undo = undo || action->text() == QStringLiteral("&Rückgängig: maxPulseTime ändern");
        }
        expect(undo, "the undo label is German");
    }
    app::WizardDialog wizard;
    wizard.setJson(QStringLiteral("{ \"switches\": 3 }"));
    expect(!wizard.preview() &&
               wizard.errors().contains(QStringLiteral("Der Abschnitt \"game\" fehlt.")),
           "the wizard's errors are German: " +
               wizard.errors().join(QLatin1Char('\n')).toStdString());
    QApplication::removeTranslator(&german);
}

void testClipboard()
{
    app::MainWindow from;
    app::MainWindow to;
    expect(from.openPath(QString::fromStdString(test::fixture("minimal-game").string())) &&
               to.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "two windows with the minimal game");
    settle();
    // Board 2 with everything on it, into the other window, onto the game.
    const std::string playfield = idOf(*from.game(), ComponentKind::Board, 2);
    from.selectComponent(playfield);
    settle();
    from.copyParts(from.selectedParts());
    const std::size_t before = to.game()->components().size();
    to.selectComponent(to.game()->game().id);
    settle();
    const std::vector<std::string> pasted = to.pasteParts();
    settle();
    expect(pasted.size() == 1, "one board pasted");
    const Component* board = to.game()->find(pasted.front());
    expect(board && board->kind == ComponentKind::Board &&
               model::intField(board->fields, "number") != 2,
           "a new board, on a free number");
    expect(to.game()->childrenOf(board->id, ComponentKind::Switch).size() == 2 &&
               to.game()->childrenOf(board->id, ComponentKind::LedString).size() == 1,
           "with its switches and its LED string");
    expect(to.game()->components().size() > before + 4, "and what belongs to them");
    to.undo();
    settle();
    expect(to.game()->components().size() == before, "one undo takes the paste back");

    // A switch onto a chosen board, from the switches' table.
    from.selectTable(ComponentKind::Switch);
    settle();
    from.tableEditor()->selectIds({idOf(*from.game(), ComponentKind::Switch, 22)});
    from.copyParts(from.selectedParts());
    const std::string cabinet = idOf(*to.game(), ComponentKind::Board, 1);
    to.selectComponent(cabinet);
    settle();
    const std::vector<std::string> switches = to.pasteParts();
    settle();
    expect(switches.size() == 1 &&
               model::textField(to.game()->find(switches.front())->fields, "board") == cabinet &&
               fieldOf(*to.game(), switches.front(), "number") != 22,
           "a copy of switch 22 on the cabinet board, on a free number");
}

} // namespace

// Back and forward through what was shown, the Settings dialog and the theme.
void testNavigationAndSettings()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string gameId = window.game()->game().id;
    std::vector<std::string> parts;
    for (const model::Component& component : window.game()->components()) {
        if (component.kind != ComponentKind::Game) {
            parts.push_back(component.id);
        }
    }
    expect(parts.size() >= 2, "the fixture has parts");
    expect(!window.navigation().canGoBack(), "nothing to go back to after opening");

    window.selectPage("tilt");
    window.selectComponent(parts[0]);
    settle();
    expect(window.navigation().canGoBack() && !window.navigation().canGoForward(),
           "back after choosing");
    window.goBack();
    settle();
    expect(window.editor()->shownPage() == "tilt", "back to the tilt page");
    window.goBack();
    settle();
    expect(window.editor()->shownId() == gameId && window.editor()->shownPage() == "overview" &&
               !window.navigation().canGoBack(),
           "back to the project's overview");
    window.goForward();
    settle();
    expect(window.editor()->shownPage() == "tilt" && window.navigation().canGoForward(),
           "forward to the tilt page");
    window.selectComponent(parts[1]);
    settle();
    expect(!window.navigation().canGoForward(), "a new place drops the ones ahead");
    // A deleted part is skipped on the way back.
    window.selectComponent(parts[0]);
    window.selectComponent(parts[1]);
    settle();
    const std::size_t before = window.navigation().size();
    expect(window.deleteComponent(parts[0], false), "deleted");
    settle();
    window.goBack();
    settle();
    expect(window.navigation().size() < before && window.editor()->shownId() != parts[0],
           "the deleted part is skipped");

    auto* toolbar = window.findChild<QToolBar*>(QStringLiteral("navigation"));
    // Back and forward first; then, after a separator, the three sort buttons.
    expect(toolbar && toolbar->actions().size() == 5 &&
               toolbar->actions().at(0)->text() == QLatin1String("&Back") &&
               toolbar->actions().at(2)->isSeparator(),
           "the toolbar has back and forward, then the sort buttons");
    // It cannot be hidden: the window's menu of bars offers it not, its own right-click none.
    std::unique_ptr<QMenu> bars(window.createPopupMenu());
    expect(!toolbar->toggleViewAction()->isVisible() &&
               toolbar->contextMenuPolicy() == Qt::PreventContextMenu &&
               (!bars || !bars->actions().contains(toolbar->toggleViewAction()) ||
                !toolbar->toggleViewAction()->isVisible()),
           "the toolbar cannot be hidden");

    // Settings, in the application menu on macOS by its role; nothing else gets a role but
    // Quit and About.
    QAction* settings = nullptr;
    int otherRoles = 0;
    for (QAction* menu : window.menuBar()->actions()) {
        for (QAction* action : menu->menu() ? menu->menu()->actions() : QList<QAction*>()) {
            if (action->menuRole() == QAction::PreferencesRole) {
                settings = action;
            } else if (action->menuRole() != QAction::NoRole &&
                       action->menuRole() != QAction::QuitRole &&
                       action->menuRole() != QAction::AboutRole) {
                ++otherRoles;
            }
        }
    }
    expect(settings != nullptr && otherRoles == 0, "Settings is the one Preferences action");

    app::SettingsDialog dialog(app::Theme::Dark, QStringLiteral("de"));
    expect(dialog.theme() == app::Theme::Dark && dialog.language() == QLatin1String("de"),
           "the dialog shows what is set");
    dialog.themeBox()->setCurrentIndex(dialog.themeBox()->findData(static_cast<int>(app::Theme::Light)));
    dialog.languageBox()->setCurrentIndex(0);
    expect(dialog.theme() == app::Theme::Light && dialog.language().isEmpty(),
           "and returns what is chosen");

    // The arrows are drawn in the text color: light on a dark theme, dark on a light one.
    auto arrowLightness = [&] {
        settle();
        const QImage image = toolbar->actions().first()->icon().pixmap(32).toImage();
        int lightest = 0;
        int darkest = 255;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor color = image.pixelColor(x, y);
                if (color.alpha() > 200) {
                    lightest = std::max(lightest, color.lightness());
                    darkest = std::min(darkest, color.lightness());
                }
            }
        }
        return std::pair{darkest, lightest};
    };
    app::applyTheme(app::Theme::Dark);
    expect(app::isDarkThemeShown(), "dark");
    expect(arrowLightness().first > 150, "the arrows are light on dark");
    app::applyTheme(app::Theme::Light);
    expect(!app::isDarkThemeShown(), "light");
    expect(arrowLightness().second < 100, "the arrows are dark on light");
    app::applyTheme(app::Theme::System);
}

// The machine's pages and a variant's: who has which fields.
void testMachineAndVariantPages()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string variant = runtime::variants(*window.game()).front()->id;

    window.selectPage("machine");
    settle();
    expect(window.editor()->fieldWidget("ioBoards.platform") != nullptr &&
               window.editor()->fieldWidget("ini.Game.Rom") == nullptr,
           "the machine's page has the platform, not the ROM");

    window.selectPage("operation");
    settle();
    expect(window.editor()->shownId() == window.game()->game().id &&
               window.editor()->fieldWidget("ini.Runtime.SwitchReplyDelayUs") != nullptr &&
               window.editor()->fieldWidget("ini.Paths.Serial") == nullptr &&
               window.editor()->fieldWidget("ini.Game.Rom") == nullptr &&
               window.editor()->fieldWidget("ini.Menu.Title") == nullptr &&
               window.editor()->fieldWidget("ini.Audio.Volume") == nullptr,
           "the machine's operation page has the bus timing, no path of an older layout, not "
           "the game's keys or the sound");

    // Tiers: an expert setting only with Show all settings; a diagnostic only when one is set,
    // apart.
    QSettings().remove(QStringLiteral("editor/allSettings"));
    window.selectPage("operation");
    settle();
    expect(window.editor()->fieldWidget("ini.Runtime.HardReset") == nullptr &&
               window.editor()->fieldWidget("ini.Runtime.DebugSwitches") == nullptr &&
               window.editor()->fieldWidget("ini.Runtime.BallSearch") != nullptr,
           "the machine's settings without the expert ones and the diagnostics");
    window.selectPage("ini");
    settle();
    expect(window.editor()->shownPage() == "operation", "no page of ppuc.ini as a file");

    // Displays: every display below it, a box on each saying whether the machine has it.
    window.selectPage("display:Pixelcade");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* active = qobject_cast<QCheckBox*>(window.editor()->fieldWidget("ini.Pixelcade.Enabled"));
    expect(window.editor()->shownPage() == "display:Pixelcade" && active &&
               !active->isChecked(),
           "an inactive DMD is reachable, its Active box unchecked");
    active->setChecked(true);
    expect(test::settingAt(*window.game(), "ini.Pixelcade.Enabled")->text() == "1",
           "checking it writes its Enabled");
    // A game's use of them, on its own Displays page: the attached DMDs it uses, a virtual DMD
    // on the backbox screen.
    const std::string variantId = runtime::variants(*window.game()).front()->id;
    window.showIssue(variantId, "ini.VirtualDMD.Enabled");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->shownId() == variantId && window.editor()->shownPage() == "display",
           "the variant has a Displays page");
    auto* usesPixelcade =
        qobject_cast<QCheckBox*>(window.editor()->fieldWidget("ini.Pixelcade.Enabled"));
    auto* virtualDmd =
        qobject_cast<QCheckBox*>(window.editor()->fieldWidget("ini.VirtualDMD.Enabled"));
    expect(usesPixelcade && usesPixelcade->isChecked() && virtualDmd &&
               !virtualDmd->isChecked() &&
               !window.editor()->fieldWidget("ini.PIN2DMD.Enabled"),
           "the attached Pixelcade used, a DMD not attached not offered");
    virtualDmd->setChecked(true);
    usesPixelcade->setChecked(false);
    const model::Component* variantNow = window.game()->find(variantId);
    expect(model::fieldAt(variantNow->fields, "ini.VirtualDMD.Enabled")->text() == "true" &&
               model::fieldAt(variantNow->fields, "ini.Pixelcade.Enabled")->text() == "0" &&
               model::fieldAt(window.game()->game().fields, "ini.Pixelcade.Enabled")->text() ==
                   "1",
           "the game shows a virtual DMD and leaves the Pixelcade off; the machine keeps it");
    QTreeWidgetItem* zedmd = nullptr;
    QTreeWidgetItem* pixelcade = nullptr;
    QTreeWidgetItemIterator items(window.tree());
    while (*items) {
        const QString page = (*items)->data(0, Qt::UserRole + 2).toString();
        if (page == QLatin1String("display:ZeDMD-WiFi")) {
            zedmd = *items;
        } else if (page == QLatin1String("display:Pixelcade")) {
            pixelcade = *items;
        }
        ++items;
    }
    expect(zedmd && pixelcade && zedmd->foreground(0) != pixelcade->foreground(0),
           "an inactive display is grey in the tree");
    // Readable on light and dark trees alike: opaque, and between the text and the background.
    QPalette light;
    light.setColor(QPalette::Text, Qt::black);
    light.setColor(QPalette::Base, Qt::white);
    QPalette dark;
    dark.setColor(QPalette::Text, QColor(225, 225, 225));
    dark.setColor(QPalette::Base, QColor(30, 30, 32));
    for (const QPalette& colors : {light, dark}) {
        window.tree()->setPalette(colors);
        QEvent change(QEvent::PaletteChange);
        QCoreApplication::sendEvent(&window, &change);
        settle();
        QTreeWidgetItemIterator again(window.tree());
        QColor grey;
        while (*again) {
            if ((*again)->data(0, Qt::UserRole + 2).toString() == QLatin1String("display:ZeDMD-WiFi")) {
                grey = (*again)->foreground(0).color();
            }
            ++again;
        }
        const QColor text = colors.color(QPalette::Text);
        const QColor base = colors.color(QPalette::Base);
        expect(grey.isValid() && grey.alpha() == 255 &&
                   std::abs(grey.lightness() - text.lightness()) > 40 &&
                   std::abs(grey.lightness() - base.lightness()) > 40,
               "the grey stands apart from the text and from the background");
    }
    window.tree()->setPalette(QPalette());
    window.selectPage("display:Translite");
    settle();
    expect(window.editor()->shownPage() == "display:Translite", "the translite's screen is there");

    // ppuc's own values count as not set: an imported config-tool game has them all.
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id,
                                    "ini.Backbox.Port", value::Value::string("6789")));
    window.selectPage("display");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->fieldWidget("ini.Backbox.Port") == nullptr,
           "an expert setting at ppuc's default stays hidden");
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id,
                                    "ini.Backbox.Port", value::Value::string("7000")));
    window.selectPage("machine");
    settle();
    window.selectPage("display");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->fieldWidget("ini.Backbox.Port") != nullptr,
           "one that differs is shown");
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-display.png").string()));

    window.selectPage("operation");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* showAll = window.editor()->findChild<QCheckBox*>(QStringLiteral("allSettings"));
    expect(showAll && !showAll->isChecked() && showAll->text().contains(QLatin1String("more")),
           "Show all settings says how many more there are");
    showAll->setChecked(true);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->fieldWidget("ini.Runtime.HardReset") != nullptr &&
               window.editor()->fieldWidget("ini.Runtime.DebugSwitches") == nullptr,
           "all settings: the expert ones too, still no diagnostics");
    window.selectPage("ini");
    settle();
    expect(window.editor()->shownPage() == "operation",
           "no page of ppuc.ini as a file with Show all settings either");
    QSettings().remove(QStringLiteral("editor/allSettings"));
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id,
                                    "ini.Runtime.DebugSwitches", value::Value::string("true")));
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id,
                                    "ini.Runtime.HardReset", value::Value::string("true")));
    window.selectPage("machine");
    settle();
    window.selectPage("operation");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* oneRun = window.editor()->findChild<QGroupBox*>(QStringLiteral("oneRunSettings"));
    expect(oneRun && oneRun->findChild<QComboBox*>(QStringLiteral("ini.Runtime.DebugSwitches")),
           "a diagnostic the project sets is shown apart, to be cleared");
    expect(window.editor()->fieldWidget("ini.Runtime.HardReset") != nullptr,
           "an expert setting with a value is shown without Show all settings");

    // The same for a device's fields: an output's romSpeed is an expert's.
    const model::Component* output = nullptr;
    for (const model::Component* candidate : window.game()->ofKind(model::ComponentKind::Output)) {
        if (!candidate->fields.find("romSpeed") && candidate->fields.find("board")) {
            output = candidate;
            break;
        }
    }
    expect(output != nullptr, "the fixture has an output without romSpeed");
    window.selectComponent(output->id);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* deviceToggle = window.editor()->findChild<QCheckBox*>(QStringLiteral("allSettings"));
    expect(window.editor()->fieldWidget("romSpeed") == nullptr &&
               window.editor()->fieldWidget("maxPulseTime") != nullptr && deviceToggle &&
               !deviceToggle->isChecked(),
           "an output's form without the expert fields, with Show all settings");
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-output.png").string()));
    deviceToggle->setChecked(true);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->fieldWidget("romSpeed") != nullptr,
           "Show all settings shows an output's expert fields");
    QSettings().remove(QStringLiteral("editor/allSettings"));
    window.selectPage("machine");
    settle();

    window.selectPage("wiring");
    settle();
    auto* wiring = window.editor()->findChild<QTextBrowser*>(QStringLiteral("wiring"));
    expect(wiring && wiring->toPlainText().contains(QLatin1String("Wiring")),
           "the wiring page shows wiring.md");
    window.resize(1200, 800);
    window.grab();
    expect(wiring->height() > window.editor()->height() / 2,
           "wiring.md takes the page's height, not a strip at its top");

    window.selectComponent(variant);
    settle();
    window.selectPage("menu");
    settle();
    // The previous form's widgets go later.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->shownId() == variant &&
               window.editor()->fieldWidget("ini.Menu.Title") != nullptr &&
               window.editor()->fieldWidget("ini.Game.Rom") == nullptr,
           "the variant's start menu card has the [Menu] keys only");

    // The ROM is the variant's own file, on its media page, not on the machine's.
    window.selectComponent(variant);
    settle();
    window.selectPage("media");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto pageFiles = [&] {
        QStringList files;
        for (app::MediaPage* page : window.editor()->findChildren<app::MediaPage*>()) {
            for (int i = 0; i < page->fileList()->count(); ++i) {
                files << page->fileList()->item(i)->text();
            }
        }
        return files;
    };
    expect(window.editor()->shownId() == window.game()->game().id &&
               !pageFiles().contains(QLatin1String("pinmame/roms/minimal.zip")),
           "the machine's media have no ROM");
    QTreeWidgetItemIterator pages(window.tree());
    while (*pages) {
        if ((*pages)->data(0, Qt::UserRole).toString() == QString::fromStdString(variant) &&
            (*pages)->data(0, Qt::UserRole + 2).toString() == QLatin1String("media")) {
            window.tree()->setCurrentItem(*pages);
        }
        ++pages;
    }
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->shownId() == variant &&
               pageFiles().contains(QLatin1String("pinmame/roms/minimal.zip")),
           "the variant's media have it");
    app::MediaPage* variantMedia = window.editor()->findChild<app::MediaPage*>();
    test::TemporaryFolder pictures;
    QImage translite(40, 30, QImage::Format_RGB32);
    translite.fill(Qt::blue);
    const std::filesystem::path png = pictures.path() / "own.png";
    expect(translite.save(QString::fromStdString(png.string())), "a picture");
    expect(variantMedia && variantMedia->setTranslite(false, png), "a translite of the variant's own");
    settle();
    const std::string ownPath = runtime::variantFilesPrefix(variant) + "translite-on.png";
    expect(std::any_of(window.game()->assets().begin(), window.game()->assets().end(),
                       [&](const model::Asset& asset) { return asset.path == ownPath; }),
           "kept as the variant's");

    // A custom game has game rules beside its effects; a rule added there is one of its.
    window.applyEdit(edit::setField(*window.game(), variant, "ini.Game.Engine",
                                    value::Value::string("script")));
    settle();
    const std::string rule = window.addRule(variant, runtime::kRuleGame);
    settle();
    const model::Component* added = window.game()->find(rule);
    expect(added && runtime::ruleRole(*added) == runtime::kRuleGame &&
               model::fieldAt(added->fields, "variants")->items().size() == 1,
           "a game rule of the variant");
    const QTreeWidgetItem* current = window.tree()->currentItem();
    expect(current && current->parent() &&
               current->parent()->text(0) == QLatin1String("Game Rules"),
           "chosen under the variant's game rules");
}

// File -> Add Variant From...: another game of the machine joins the active project, as one step.
// A project folder opens as the project it is, and Save writes back into it.
void testProjectFolderInTheWindow()
{
    test::TemporaryFolder folder;
    const std::filesystem::path project = folder.path() / "game";
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
               "opens");
        settle();
        expect(window.saveTo(project) && !window.isModified(), "saves as a project folder");
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(project.string())), "the folder opens");
    settle();
    expect(!window.isModified(), "as a saved project, not as an import");
    expect(window.saveTo(project), "and saving writes it back");
    expect(std::filesystem::exists(project / "project" / "manifest.json"), "into the folder");
}

// A rule's page is its Lua: the fields are in a sidebar on the right that can be closed.
void testRuleSidebar()
{
    QSettings().remove(QStringLiteral("editor/ruleSidebar"));
    QSettings().remove(QStringLiteral("editor/ruleSidebarSizes"));
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string rule = window.game()->ofKind(ComponentKind::Rule).front()->id;
    window.selectComponent(rule);
    settle();
    auto* toggle = window.editor()->findChild<QToolButton*>(QStringLiteral("ruleDetails"));
    auto* sidebar = window.editor()->findChild<QWidget*>(QStringLiteral("ruleDetailsBox"));
    auto* summary = window.editor()->findChild<QLabel*>(QStringLiteral("ruleSummary"));
    auto* splitter = window.editor()->findChild<QSplitter*>(QStringLiteral("ruleSplitter"));
    expect(toggle && sidebar && summary && splitter, "a rule has a sidebar beside its Lua");
    expect(toggle->isChecked() && !sidebar->isHidden() && summary->isHidden(), "open at first");
    expect(splitter->indexOf(sidebar) == 1, "on the right");
    expect(sidebar->findChild<QLineEdit*>() != nullptr, "with the rule's fields in it");
    toggle->click();
    expect(sidebar->isHidden() && !summary->isHidden() &&
               summary->text().contains(QLatin1String("Order")),
           "closed, the bar sums the rule up");
    window.selectTable(ComponentKind::Switch);
    settle();
    window.selectComponent(rule);
    settle();
    toggle = window.editor()->findChild<QToolButton*>(QStringLiteral("ruleDetails"));
    expect(toggle && !toggle->isChecked(), "and it stays closed for the next rule");
    toggle->click();
}

// Waits until the condition holds, at most a few seconds, handling events meanwhile.
template <typename Condition> bool waitFor(Condition condition)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < 5000) {
        QApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return condition();
}

// lua-language-server's protocol, against a stand-in that answers as the real one does.
void testLuaLanguageServer()
{
    test::TemporaryFolder folder;
    std::filesystem::create_directories(folder.path() / "rules");
    app::LuaLanguageServer server;
    QString diagnosedFile;
    QList<app::LuaLanguageServer::Diagnostic> found;
    bool diagnosed = false;
    QObject::connect(&server, &app::LuaLanguageServer::diagnostics,
                     [&](const QString& file, const QList<app::LuaLanguageServer::Diagnostic>& list) {
                         diagnosedFile = file;
                         found = list;
                         diagnosed = true;
                     });
    int hoverId = -1;
    QString hoverText;
    QObject::connect(&server, &app::LuaLanguageServer::hoverReady,
                     [&](int id, const QString& text) {
                         hoverId = id;
                         hoverText = text;
                     });
    QString definitionFile;
    int definitionLine = -1;
    QObject::connect(&server, &app::LuaLanguageServer::definitionReady,
                     [&](int, const QString& file, int line) {
                         definitionFile = file;
                         definitionLine = line;
                     });
    expect(server.start(QStringLiteral(PPUC_CONFIG_FAKE_LUA_SERVER),
                        QString::fromStdString(folder.path().string())),
           "the server starts");
    server.open(QStringLiteral("rules/0010-a.lua"), QStringLiteral("foo()\n"));
    expect(waitFor([&] { return diagnosed; }), "its warnings come");
    expect(diagnosedFile == QLatin1String("rules/0010-a.lua") && found.size() == 1 &&
               !found.first().error && found.first().message == QLatin1String("fake warning"),
           "for the file, warnings and errors only");
    const int hover = server.hover(QStringLiteral("rules/0010-a.lua"), 0, 1);
    expect(waitFor([&] { return hoverId == hover; }), "a hover is answered");
    expect(hoverText == QLatin1String("function foo()\nfake hover"),
           "as plain text: " + hoverText.toStdString());
    server.definition(QStringLiteral("rules/0010-a.lua"), 0, 1);
    expect(waitFor([&] { return definitionLine >= 0; }) &&
               definitionFile == QLatin1String("rules/0010-a.lua") && definitionLine == 2,
           "a definition is a workspace path and a line");
}

// The rules editor with the server: its warnings are marked, and a definition opens its rule.
void testRuleEditorWithLanguageServer()
{
    app::RunSettings settings = app::loadRunSettings();
    const QString before = settings.luaLanguageServer;
    settings.luaLanguageServer = QStringLiteral(PPUC_CONFIG_FAKE_LUA_SERVER);
    app::saveRunSettings(settings);
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
               "opens");
        settle();
        window.selectComponent(window.game()->ofKind(ComponentKind::Rule).front()->id);
        settle();
        auto* lua = window.editor()->findChild<app::LuaEditor*>();
        expect(lua != nullptr, "the rule's Lua");
        expect(waitFor([&] { return lua->textEdit()->marks().count(1) > 0; }),
               "the server's warning is marked on its line");
        lua->goToLine(1);
        expect(lua->hint()->text().contains(QLatin1String("fake warning")),
               "and said on the line: " + lua->hint()->text().toStdString());
        Q_EMIT lua->textEdit()->definitionAt(0, 0);
        expect(waitFor([&] { return lua->textEdit()->textCursor().blockNumber() == 2; }),
               "a definition in the same rule goes to its line");
    }
    // A definition outside the rules (here ppuc's API) is said where the cursor is.
    qputenv("FAKE_DEFINITION", "library/ppuc.lua");
    {
        app::MainWindow window;
        expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
               "opens");
        settle();
        window.selectComponent(window.game()->ofKind(ComponentKind::Rule).front()->id);
        settle();
        auto* lua = window.editor()->findChild<app::LuaEditor*>();
        expect(waitFor([&] { return lua->textEdit()->marks().count(1) > 0; }), "the server runs");
        Q_EMIT lua->textEdit()->definitionAt(0, 0);
        expect(waitFor([] { return QToolTip::text().contains(QLatin1String("ppuc's API")); }),
               "a definition in ppuc's API is named: " + QToolTip::text().toStdString());
    }
    qunsetenv("FAKE_DEFINITION");
    settings.luaLanguageServer = before;
    app::saveRunSettings(settings);
}

void testAddVariantFrom()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    expect(window.addVariantFromPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the same game is added as a variant");
    settle();
    expect(window.projectCount() == 1 && runtime::variants(*window.game()).size() == 2,
           "to the open project, not as a project of its own");
    const model::Component* current = window.game()->find(window.editor()->shownId());
    expect(current && current->kind == ComponentKind::Variant, "the new variant is shown");
    window.undo();
    settle();
    expect(runtime::variants(*window.game()).size() == 1, "and undone in one step");
}

// Every field says what it is, on its label too; an output's two wires are kept apart.
void testHelpAndWires()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string button = idOf(*window.game(), ComponentKind::Switch, 13);
    window.selectComponent(button);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QWidget* buttonField = window.editor()->fieldWidget("button");
    QLabel* buttonLabel = nullptr;
    for (QLabel* label : window.editor()->findChildren<QLabel*>()) {
        if (label->buddy() == buttonField) {
            buttonLabel = label;
        }
    }
    expect(buttonField && buttonLabel && buttonLabel->toolTip().contains(QLatin1String("cabinet")) &&
               buttonField->toolTip() == buttonLabel->toolTip(),
           "the cabinet button's label and box say what it is");

    const std::string flipper = idOf(*window.game(), ComponentKind::Output, 45);
    window.selectComponent(flipper);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* power = qobject_cast<QLineEdit*>(window.editor()->fieldWidget("cableColors.0"));
    auto* ground = qobject_cast<QLineEdit*>(window.editor()->fieldWidget("cableColors.1"));
    expect(power && ground && power->toolTip().contains(QLatin1String("supply")),
           "an output has a wire to power and one to ground");
    ground->setText(QStringLiteral("Blk"));
    Q_EMIT ground->textEdited(QStringLiteral("Blk"));
    const value::Value* wires = window.game()->find(flipper)->fields.find("cableColors");
    expect(wires && wires->items().size() == 2 && wires->items()[0].text().empty() &&
               wires->items()[1].text() == "Blk",
           "the ground wire stays the second when the first has no color");
}

// The project's start page: its checklist, step by step; New Project by the way chosen.
void testOverviewAndNewProject()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->shownId() == window.game()->game().id &&
               window.editor()->shownPage() == "overview",
           "an opened project shows its overview");
    auto* overview = window.editor()->findChild<QWidget*>(QStringLiteral("overview"));
    expect(overview && overview->findChildren<QGroupBox*>().size() == 4,
           "the overview has four steps");
    auto* machineStep = overview->findChild<QGroupBox*>(QStringLiteral("step1"));
    auto* machineStatus = machineStep->findChild<QLabel*>(QStringLiteral("status"));
    expect(machineStatus && machineStatus->text().contains(QLatin1String("3 board")),
           "the machine step counts the boards");
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-overview.png").string()));
    machineStep->findChild<QPushButton*>(QStringLiteral("open"))->click();
    settle();
    expect(window.editor()->shownPage() == "machine" ||
               window.editor()->shownId() != window.game()->game().id,
           "Open goes to the step's place");

    // A step's count of errors or warnings is a link: the Issues list shows just those, and the
    // first of them opens.
    const std::string flipper = idOf(*window.game(), ComponentKind::Output, 45);
    window.selectComponent(flipper);
    settle();
    field<QSpinBox>(window, "maxPulseTime")->setValue(0);
    settle();
    const std::vector<validate::Issue> issues = validate::validate(*window.game());
    const auto wiringIssue = std::find_if(issues.begin(), issues.end(), [&](const auto& issue) {
        return validate::stepOf(*window.game(), issue) == validate::Step::Wiring;
    });
    expect(wiringIssue != issues.end(), "a wiring issue");
    const bool isError = wiringIssue->severity == validate::Severity::Error;
    window.selectComponent(window.game()->game().id);
    window.selectPage("overview");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* wiringStatus = window.editor()
                             ->findChild<QGroupBox*>(QStringLiteral("step2"))
                             ->findChild<QLabel*>(QStringLiteral("status"));
    const QString href = isError ? QStringLiteral("errors") : QStringLiteral("warnings");
    expect(wiringStatus->text().contains(QStringLiteral("<a href=\"%1\">").arg(href)),
           "the wiring step's count is a link");
    Q_EMIT wiringStatus->linkActivated(href);
    settle();
    int listed = 0;
    for (int row = 0; row < window.issueList()->count(); ++row) {
        listed += window.issueList()->item(row)->isHidden() ? 0 : 1;
    }
    auto* filterBar = window.findChild<QWidget*>(QStringLiteral("issueFilter"));
    expect(listed >= 1 && listed < window.issueList()->count() + 1 && filterBar &&
               filterBar->isVisibleTo(&window) && window.editor()->shownId() == wiringIssue->componentId,
           "the Issues list shows the step's issues only, and the first opens");
    window.findChild<QPushButton*>(QStringLiteral("showAllIssues"))->click();
    settle();
    bool allShown = !filterBar->isVisibleTo(&window);
    for (int row = 0; row < window.issueList()->count(); ++row) {
        allShown = allShown && !window.issueList()->item(row)->isHidden();
    }
    expect(allShown, "Show All Issues lists them all again");
    window.undo();
    settle();

    // Packs and Rules says what the generator writes for the switches the project leaves unset.
    window.selectComponent(runtime::variants(*window.game()).front()->id);
    settle();
    window.selectPage("packs");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* rules = qobject_cast<QComboBox*>(window.editor()->fieldWidget("ini.Runtime.Rules"));
    auto* altSound =
        qobject_cast<QComboBox*>(window.editor()->fieldWidget("ini.Runtime.AltSound"));
    expect(rules && rules->itemText(0).contains(QLatin1String("automatic: true")) && altSound &&
               altSound->itemText(0).contains(QLatin1String("automatic: not written")),
           "the rules on by the fixture's rule, no AltSound without a pack");

    window.newProjectOf(app::MainWindow::NewPath::CustomGame);
    settle();
    const model::Component* variant = runtime::variants(*window.game()).front();
    expect(runtime::variantEngine(*variant) == "script" &&
               model::fieldAt(variant->fields, "gameYaml.emGame.enabled") &&
               model::fieldAt(variant->fields, "gameYaml.emGame.enabled")->toBool().value_or(false),
           "a new custom game: a script variant with its game flow on");
    window.newProjectOf(app::MainWindow::NewPath::OriginalRom);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(runtime::variantEngine(*runtime::variants(*window.game()).front()) == "pinmame",
           "a new machine with its original ROM: a PinMAME variant");
    auto* fresh = window.editor()->findChild<QWidget*>(QStringLiteral("overview"));
    auto* games = fresh ? fresh->findChild<QGroupBox*>(QStringLiteral("step3")) : nullptr;
    expect(games && games->findChild<QLabel*>(QStringLiteral("status"))
                        ->text()
                        .contains(QLatin1String("without its ROM")),
           "its overview says the ROM is missing");
}

// An issue is a link: one click goes to the page with its field.
void testIssueLinks()
{
    QSettings().remove(QStringLiteral("editor/allSettings"));
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const model::Game& game = *window.game();
    const model::Component* knocker = nullptr;
    const model::Component* button = nullptr;
    for (const model::Component* output : game.ofKind(ComponentKind::Output)) {
        if (model::intField(output->fields, "number") == 7) {
            knocker = output;
        }
    }
    for (const model::Component* sw : game.ofKind(ComponentKind::Switch)) {
        if (model::intField(sw->fields, "number") == 13) {
            button = sw;
        }
    }
    expect(knocker && button, "the fixture's knocker and switch 13");
    const std::string knockerId = knocker->id;
    window.applyEdit(edit::setField(game, knockerId, "fastFlipSwitch",
                                    value::Value::string(button->id)));
    window.applyEdit(edit::setField(*window.game(), knockerId, "coolDownTime",
                                    value::Value::integer(0)));
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id,
                                    "ini.Runtime.DebugSwitches", value::Value::string("true")));
    settle();
    auto click = [&](const char* text) {
        for (int i = 0; i < window.issueList()->count(); ++i) {
            QListWidgetItem* item = window.issueList()->item(i);
            if (item->text().contains(QLatin1String(text))) {
                Q_EMIT window.issueList()->itemClicked(item);
                settle();
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                return true;
            }
        }
        return false;
    };
    expect(click("no cool-down") && window.editor()->shownId() == knockerId &&
               window.editor()->fieldWidget("coolDownTime") != nullptr,
           "a kick's missing cool-down: its output, with the field");
    expect(click("DebugSwitches") &&
               window.editor()->shownId() == window.game()->game().id &&
               window.editor()->shownPage() == "operation" &&
               window.editor()->fieldWidget("ini.Runtime.DebugSwitches") != nullptr,
           "a diagnostic saved in the project: the machine's Operation page");
    expect(!app::ComponentEditor::showAllSettings(), "neither needed Show all settings");
}

// The library: every file once, on its page and in the picker; a file used from it elsewhere.
void testLibrary()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string variant = runtime::variants(*window.game()).front()->id;
    window.selectPage("library");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* browser = window.editor()->findChild<app::AssetBrowser*>();
    expect(browser && browser->grid()->count() >= 2, "the library lists the fixture's files");
    QListWidgetItem* translite = nullptr;
    for (int i = 0; i < browser->grid()->count(); ++i) {
        if (browser->grid()->item(i)->text() == QLatin1String("translite-on.png")) {
            translite = browser->grid()->item(i);
        }
    }
    expect(translite != nullptr, "with the translite");
    browser->grid()->setCurrentItem(translite);
    expect(browser->details()->text().contains(QLatin1String("Translite of")),
           "it says who uses it");
    // A picture is shown zoomable, for reading a scanned page; a PDF, a scanned manual, in
    // place where Qt PDF is built in.
    {
        test::TemporaryFolder pdfFolder;
        const std::filesystem::path pngFile = pdfFolder.path() / "Locations.png";
        QImage scan(200, 300, QImage::Format_RGB32);
        scan.fill(Qt::white);
        expect(scan.save(QString::fromStdString(pngFile.string())), "a scanned page");
        const std::filesystem::path pdfFile = pdfFolder.path() / "Manual.pdf";
        {
            QPdfWriter writer(QString::fromStdString(pdfFile.string()));
            QPainter painter(&writer);
            painter.drawText(100, 100, QStringLiteral("Solenoid Locations"));
        }
        window.selectPage("sources");
        settle();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        expect(window.editor()->findChild<app::SourcesPage*>()->addDocument(pdfFile), "a PDF");
        settle();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        expect(window.editor()->findChild<app::SourcesPage*>()->addDocument(pngFile), "a picture");
        settle();
        window.selectPage("library");
        settle();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        browser = window.editor()->findChild<app::AssetBrowser*>();
        browser->selectEntry("|project/media/manuals/Locations.png");
        app::ZoomPicture* picture = browser->picturePreview();
        expect(picture && !picture->picture().isNull() && picture->zoom() == 1.0,
               "the picture is previewed, fitted");
        picture->resize(300, 300);
        picture->zoomAt(2.0, QPointF(150, 150));
        expect(picture->zoom() == 2.0, "and zooms");
        browser->selectEntry("|project/media/manuals/Manual.pdf");
#ifdef PPUC_CONFIG_PDF
        expect(browser->showsPdf(), "the PDF is shown in place");
#else
        expect(!browser->showsPdf(), "no PDF in place without Qt PDF");
#endif
    }
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-library.png").string()));

    // The picker shows only what the form takes.
    app::AssetPicker picker(window.game(), {runtime::AssetType::Image}, QStringLiteral("Pick"),
                            QString(), &window);
    bool onlyImages = picker.browser()->grid()->count() >= 1;
    for (int i = 0; i < picker.browser()->grid()->count(); ++i) {
        onlyImages = onlyImages && picker.browser()->grid()->item(i)->text().endsWith(
                                       QLatin1String(".png"));
    }
    expect(onlyImages, "the picker offers pictures only");

    // Used from the library: the machine's translite as the variant's attract translite, the
    // same file under the variant's name for it.
    std::optional<runtime::LibraryEntry> entry;
    for (const runtime::LibraryEntry& candidate : runtime::library(*window.game())) {
        if (candidate.place == "translite-on.png") {
            entry = candidate;
        }
    }
    app::MediaPage page(window.game(), [&window](edit::Command command) {
        window.applyEdit(std::move(command));
    }, nullptr, variant);
    expect(entry && page.setTranslite(true, *entry), "the translite from the library");
    const std::string placed = runtime::variantFilesPrefix(variant) + "translite-off.png";
    expect(std::any_of(window.game()->assets().begin(), window.game()->assets().end(),
                       [&](const model::Asset& asset) { return asset.path == placed; }),
           "is the variant's attract translite now");

    // A playfield picture from the library: copied to the project's location pictures.
    app::PlayfieldPage playfield(window.game(), [&window](edit::Command command) {
        window.applyEdit(std::move(command));
    });
    expect(playfield.addPicture(*entry) &&
               std::any_of(window.game()->assets().begin(), window.game()->assets().end(),
                           [](const model::Asset& asset) {
                               return asset.path == "project/media/locations/translite-on.png";
                           }),
           "a playfield picture from the library");

    // The start menu card's pictures: a file of the game folder named as it is, a project
    // picture copied into the variant's menu/.
    window.showIssue(variant, "ini.Menu.Image");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->shownPage() == "menu" &&
               window.editor()->fieldWidget("ini.Menu.Image.choose") != nullptr,
           "the card's picture has Choose...");
    expect(window.editor()->setMenuImage("Image", *entry) &&
               model::fieldAt(window.game()->find(variant)->fields, "ini.Menu.Image")->text() ==
                   "translite-on.png",
           "a file of the game folder, named as it is");
    std::optional<runtime::LibraryEntry> projectPicture;
    for (const runtime::LibraryEntry& candidate : runtime::library(*window.game())) {
        if (candidate.role == runtime::AssetRole::ProjectPicture) {
            projectPicture = candidate;
        }
    }
    expect(projectPicture && window.editor()->setMenuImage("SelectedImage", *projectPicture) &&
               model::fieldAt(window.game()->find(variant)->fields, "ini.Menu.SelectedImage")
                       ->text() == "menu/translite-on.png" &&
               std::any_of(window.game()->assets().begin(), window.game()->assets().end(),
                           [&](const model::Asset& asset) {
                               return asset.path == runtime::variantFilesPrefix(variant) +
                                                        "menu/translite-on.png";
                           }),
           "a project picture, copied into the variant's menu/");
}

// The pack editors (app/PackEditor.h): a new PUP pack and a new AltSound pack edited in their
// tables and put into the variant's files as one edit, which Undo takes back.
void testPackEditors()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string variant = runtime::variants(*window.game()).front()->id;
    app::MediaPage page(window.game(), [&window](edit::Command command) {
        window.applyEdit(std::move(command));
    }, nullptr, variant);
    test::TemporaryFolder folder;
    const std::filesystem::path video = folder.path() / "clip.mp4";
    const std::filesystem::path sample = folder.path() / "ten.wav";
    expect(io::writeTextFile(video, "video") && io::writeTextFile(sample, "sound"),
           "files to add");
    const auto has = [&window](const std::string& path) -> const model::Asset* {
        for (const model::Asset& asset : window.game()->assets()) {
            if (asset.path == path) {
                return &asset;
            }
        }
        return nullptr;
    };

    const std::string pupFolder = "pup/pupvideos/test/";
    app::PupPackEditor pup(runtime::newPupPack(pupFolder), {});
    pup.addPlaylist("videos");
    pup.addVideos("videos", {video});
    const std::size_t line = pup.addTrigger();
    app::CsvTable* triggers = pup.triggers();
    const int row = triggers->rowOf(line);
    expect(row == 0 && triggers->item(row, 5)->text() == QLatin1String("videos") &&
               triggers->item(row, 3)->text() == QLatin1String("D0"),
           "a new trigger on the playlist, D0 the first");
    triggers->item(row, 2)->setText(QStringLiteral("Say \"hello\""));
    expect(pup.pack().triggers.csv.lines[line].field(runtime::kTriggerDescription) ==
               "Say hello",
           "an edited cell goes into the pack, without quotes");
    triggers->setField(line, 6, QStringLiteral("clip.mp4"));
    expect(pup.pack().triggers.csv.lines[line].field(runtime::kTriggerFile) == "clip.mp4",
           "a chosen file");
    expect(pup.issueList()->count() == 1 &&
               pup.issueList()->item(0)->text() == QLatin1String("No problems found."),
           "the new pack has no problems");
    triggers->setField(line, 6, QStringLiteral("other.mp4"));
    expect(pup.issueList()->item(0)->text().startsWith(QLatin1String("Error:")),
           "a file the playlist lacks is an error");
    triggers->setField(line, 6, QStringLiteral("clip.mp4"));

    page.applyPackFiles(pupFolder, pup.changedFiles());
    const std::string prefix = runtime::variantFilesPrefix(variant);
    const model::Asset* written = has(prefix + pupFolder + "triggers.pup");
    expect(written && written->bytes &&
               written->bytes->find(",Say hello,D0,2,videos,clip.mp4,") != std::string::npos,
           "the pack's files are the variant's");
    expect(has(prefix + pupFolder + "videos/clip.mp4") &&
               has(prefix + pupFolder + "screens.pup"),
           "with the video and the screens");
    window.undo();
    expect(!has(prefix + pupFolder + "triggers.pup") &&
               !has(prefix + pupFolder + "videos/clip.mp4"),
           "the pack's edit is one step to undo");

    const std::string soundFolder = "pinmame/altsound/test/";
    app::AltSoundPackEditor sounds(runtime::newAltSoundPack(soundFolder), {});
    const std::size_t first = sounds.addSamples({sample});
    app::CsvTable* rows = sounds.sounds();
    expect(rows->item(rows->rowOf(first), 0)->text() == QLatin1String("0x1000") &&
               rows->item(rows->rowOf(first), 2)->text() == QLatin1String("samples/ten.wav"),
           "a sample added with the first own ID");
    expect(rows->isColumnHidden(8), "PPUC's columns are hidden in a classic pack");
    sounds.showPpucColumns(true);
    rows->item(rows->rowOf(first), 8)->setText(QStringLiteral("1"));
    rows->item(rows->rowOf(first), 6)->setCheckState(Qt::Checked);
    page.applyPackFiles(soundFolder, sounds.changedFiles());
    const model::Asset* csv = has(prefix + soundFolder + "altsound.csv");
    expect(csv && csv->bytes &&
               *csv->bytes == "ID,CHANNEL,DUCK,GAIN,LOOP,STOP,NAME,FNAME,GROUP\n"
                              "0x1000,-1,100,100,100,0,ten,samples/ten.wav,1\n",
           "the AltSound pack with the new column: " + (csv && csv->bytes ? *csv->bytes : ""));

    app::AltSoundPackEditor gsound(
        runtime::readAltSoundPack({model::Asset{soundFolder + "g-sound.csv", {}, {}, {},
                                                std::make_shared<const std::string>("ID\n")}},
                                  soundFolder),
        {});
    expect(gsound.sounds() == nullptr && gsound.changedFiles().empty(),
           "a G-Sound pack is not edited");
}

// The machine's monitors, the screens chosen from them by name; a machine's issue on its page.
// A string's LEDs in the tree by their position; its effects under "Effects", first.
void testLedTreeOrder()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string string = window.game()->ofKind(ComponentKind::LedString).front()->id;
    edit::LedRun run;
    run.first = 1;
    run.last = 3;
    run.number = 2;
    expect(window.addLedRun(string, run), "LEDs at 1 to 3");
    settle();
    // The project's order no longer the string's: the LED at 1 moves to 9.
    std::string moved;
    for (const Component* led : window.game()->childrenOf(string, ComponentKind::Led)) {
        if (model::intField(led->fields, "ledNumber") == 1) {
            moved = led->id;
        }
    }
    window.applyEdit(edit::setField(*window.game(), moved, "ledNumber", Value::integer(9)));
    std::string effect;
    window.applyEdit(
        edit::addComponent(*window.game(), ComponentKind::LedEffect, string, &effect));
    window.applyEdit(
        edit::setField(*window.game(), effect, "description", Value::string("Chase")));
    settle();
    QTreeWidgetItem* stringItem = nullptr;
    QTreeWidgetItemIterator items(window.tree());
    while (*items) {
        if ((*items)->data(0, Qt::UserRole).toString().toStdString() == string &&
            !(*items)->data(0, Qt::UserRole + 1).isValid()) {
            stringItem = *items;
        }
        ++items;
    }
    expect(stringItem != nullptr, "the string in the tree");
    QTreeWidgetItem* effects = stringItem->child(0);
    expect(effects->text(0) == QLatin1String("Effects") && effects->childCount() == 1,
           "its effects under Effects, first");
    // The LEDs under a heading of their own after it, folded, by number.
    QTreeWidgetItem* ledGroup = stringItem->child(1);
    expect(stringItem->childCount() == 2 && ledGroup->text(0) == QLatin1String("LEDs") &&
               ledGroup->data(0, Qt::UserRole + 1).isValid() && !ledGroup->isExpanded(),
           "its LEDs under LEDs, after the effects, folded");
    std::vector<int64_t> positions;
    std::vector<int64_t> numbers;
    for (int i = 0; i < ledGroup->childCount(); ++i) {
        const std::string id = ledGroup->child(i)->data(0, Qt::UserRole).toString().toStdString();
        if (const Component* led = window.game()->find(id)) {
            positions.push_back(model::intField(led->fields, "ledNumber"));
            numbers.push_back(model::intField(led->fields, "number"));
        }
    }
    std::sort(positions.begin(), positions.end());
    expect(positions == std::vector<int64_t>{0, 2, 3, 9} &&
               std::is_sorted(numbers.begin(), numbers.end()),
           "its LEDs, by their number");
    // Under their headings without "LED" or "LED Effect" in front; an LED's color is round.
    for (QTreeWidgetItem* item : {ledGroup->child(0), effects->child(0)}) {
        expect(!item->text(0).startsWith(QLatin1String("LED ")),
               "no kind in front: " + item->text(0).toStdString());
    }
    expect(effects->child(0)->text(0) == QLatin1String("Chase"), "the effect by its name");
    const QImage icon = ledGroup->child(0)->icon(0).pixmap(14, 14).toImage();
    expect(!icon.isNull() && icon.pixelColor(0, 0).alpha() == 0 &&
               icon.pixelColor(icon.width() / 2, icon.height() / 2).alpha() == 255,
           "an LED's color round: clear in the corner, filled in the middle");
}

// A board's devices are grouped like a string's LEDs: a folded heading for each kind, every
// output under Outputs whatever its type, and under a heading a part's label without its kind.
void testBoardDeviceGroups()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    std::string playfield;
    for (const Component* board : window.game()->ofKind(ComponentKind::Board)) {
        if (model::intField(board->fields, "number") == 2) {
            playfield = board->id;
        }
    }
    const std::string flasher = window.addComponent(ComponentKind::Output, playfield);
    window.applyEdit(edit::setField(*window.game(), flasher, "type", Value::string("flasher")));
    window.applyEdit(
        edit::setField(*window.game(), flasher, "description", Value::string("Pop Flash")));
    settle();
    const auto boardItem = [&]() -> QTreeWidgetItem* {
        QTreeWidgetItemIterator it(window.tree());
        for (; *it; ++it) {
            if ((*it)->data(0, Qt::UserRole).toString().toStdString() == playfield &&
                !(*it)->data(0, Qt::UserRole + 1).isValid() &&
                !(*it)->data(0, Qt::UserRole + 2).isValid()) {
                return *it;
            }
        }
        return nullptr;
    };
    QTreeWidgetItem* board = boardItem();
    expect(board != nullptr, "the board in the tree");
    QStringList titles;
    for (int i = 0; i < board->childCount(); ++i) {
        QTreeWidgetItem* group = board->child(i);
        titles << QStringLiteral("%1 %2").arg(group->text(0)).arg(group->childCount());
        // Folded, but where the new output is: it is selected, and shown.
        expect(group->data(0, Qt::UserRole + 1).isValid() &&
                   group->isExpanded() == (group->text(0) == QLatin1String("Outputs")),
               "a folded heading: " + group->text(0).toStdString());
    }
    expect(titles == QStringList{QStringLiteral("Switches 2"), QStringLiteral("Outputs 2"),
                                 QStringLiteral("LED Strings 1")},
           "switches, outputs of every type, LED strings: " + titles.join(u',').toStdString());
    // No kind in front under a heading: the heading says it.
    QStringList labels;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < board->child(i)->childCount(); ++j) {
            labels << board->child(i)->child(j)->text(0);
        }
    }
    for (const QString& label : labels) {
        expect(!label.startsWith(QLatin1String("Switch ")) &&
                   !label.startsWith(QLatin1String("Output ")) &&
                   !label.startsWith(QLatin1String("LED String ")),
               "no kind in front: " + label.toStdString());
    }
    const QString number =
        QString::number(model::intField(window.game()->find(flasher)->fields, "number"));
    expect(labels.contains(number + QStringLiteral(" Pop Flash")),
           "the flasher by number and name: " + labels.join(u',').toStdString());
    // Its number bold: the tree's delegate draws as many characters bold as the item says.
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < board->child(i)->childCount(); ++j) {
            QTreeWidgetItem* part = board->child(i)->child(j);
            QString digits = part->text(0).section(u' ', 0, 0);
            if (!digits.at(0).isDigit()) {
                digits.clear(); // A string without a number: nothing bold.
            }
            expect(part->data(0, Qt::UserRole + 12).toInt() == digits.size(),
                   "its number bold: " + part->text(0).toStdString());
        }
    }
    window.tree()->grab();
    // Open, Outputs stays open through the next edit.
    window.applyEdit(
        edit::setField(*window.game(), flasher, "description", Value::string("Pop Flasher")));
    settle();
    board = boardItem();
    expect(board->child(1)->text(0) == QLatin1String("Outputs") && board->child(1)->isExpanded(),
           "Outputs still open");
    // Sorted by number unless chosen by name: the board's switches are 112 Lower Right Flipper
    // Button and 111 Lower Right Flipper EOS in the project.
    const auto partsOf = [&](int heading, const char* key) {
        std::vector<std::string> values;
        QTreeWidgetItem* group = boardItem()->child(heading);
        for (int i = 0; i < group->childCount(); ++i) {
            const Component* part = window.game()->find(
                group->child(i)->data(0, Qt::UserRole).toString().toStdString());
            values.push_back(std::string(key) == "number"
                                 ? std::to_string(model::intField(part->fields, "number") + 1000)
                                 : model::textField(part->fields, key));
        }
        return values;
    };
    expect(app::MainWindow::partOrder() == QLatin1String("number"), "by number at first");
    for (int heading = 0; heading < 2; ++heading) {
        const auto numbers = partsOf(heading, "number");
        expect(std::is_sorted(numbers.begin(), numbers.end()), "by number");
    }
    window.setPartOrder(QStringLiteral("name"));
    settle();
    for (int heading = 0; heading < 2; ++heading) {
        auto names = partsOf(heading, "description");
        for (std::string& name : names) {
            name = QString::fromStdString(name).toLower().toStdString();
        }
        expect(std::is_sorted(names.begin(), names.end()), "by name");
    }
    expect(partsOf(0, "number").front() == "1112", "by name the button first, 112");
    // Two buttons in the toolbar choose it too, and show the choice from the menu.
    QToolBar* toolbar = window.findChild<QToolBar*>(QStringLiteral("navigation"));
    QAction* byNumber = nullptr;
    QAction* byNameButton = nullptr;
    for (QAction* action : toolbar->actions()) {
        if (action->data().toString() == QLatin1String("number")) {
            byNumber = action;
        } else if (action->data().toString() == QLatin1String("name")) {
            byNameButton = action;
        }
    }
    expect(byNumber && byNameButton && byNameButton->isChecked() && !byNumber->icon().isNull(),
           "sort buttons in the toolbar, By Name checked");
    byNumber->trigger();
    settle();
    expect(app::MainWindow::partOrder() == QLatin1String("number") && byNumber->isChecked() &&
               partsOf(0, "number").front() == "1111",
           "By Number from the toolbar: 111 first");
    window.setPartOrder(QStringLiteral("name"));
    expect(byNameButton->isChecked() && !byNumber->isChecked(), "the toolbar follows the menu");
    window.setPartOrder(QStringLiteral("number"));
}

// An LED effect plays as io-boards plays it: WS2812FX on the effect's segment, or the string.
void testLedEffectPreview()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string string = window.game()->ofKind(ComponentKind::LedString).front()->id;
    window.applyEdit(edit::setField(*window.game(), string, "amount", Value::integer(12)));
    std::string effect;
    window.applyEdit(edit::addComponent(*window.game(), ComponentKind::LedEffect, string, &effect));
    Value red = Value::list();
    red.push(Value::string("FF0000"));
    window.applyEdit(edit::setField(*window.game(), effect, "colors", red));
    window.applyEdit(edit::setField(*window.game(), effect, "effect", Value::integer(0)));
    window.selectComponent(effect);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* preview = window.editor()->findChild<app::LedEffectPreview*>();
    expect(preview != nullptr, "the effect's page plays it");
    preview->advance(100);
    std::vector<uint32_t> leds = preview->colors();
    expect(preview->ledCount() == 12 && leds.size() == 12 &&
               std::all_of(leds.begin(), leds.end(),
                           [](uint32_t c) { return (c >> 16) >= 0xF0 && (c & 0xFFFF) == 0; }),
           "static red on all 12 LEDs of the string: " + std::to_string(preview->ledCount()) + " " +
               (leds.empty() ? std::string("none") : std::to_string(leds.front())));

    // Blink: on and off in turn, as the edit says, without leaving the page.
    window.applyEdit(edit::setField(*window.game(), effect, "effect", Value::integer(1)));
    window.applyEdit(edit::setField(*window.game(), effect, "speed", Value::integer(1000)));
    preview->play(*app::ledEffectRun(*window.game(), effect));
    std::set<uint32_t> seen;
    for (int step = 0; step < 30; ++step) {
        preview->advance(100);
        seen.insert(preview->colors().front() >> 16 >= 0xF0 ? 1u : preview->colors().front());
    }
    expect(seen.count(1u) && seen.count(0), "blink turns the LEDs on and off");
    window.applyEdit(edit::setField(*window.game(), effect, "effect", Value::integer(12)));
    preview->play(*app::ledEffectRun(*window.game(), effect));
    preview->advance(700);
    preview->update();
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-led-effect.png").string()));

    // On a segment: its LEDs only.
    Value segments = Value::list();
    Value range = Value::map();
    range.set("number", Value::integer(2));
    range.set("from", Value::integer(3));
    range.set("to", Value::integer(7));
    segments.push(range);
    window.applyEdit(edit::setField(*window.game(), string, "segments", segments));
    window.applyEdit(edit::setField(*window.game(), effect, "segment", Value::integer(2)));
    const std::optional<app::LedEffectRun> run = app::ledEffectRun(*window.game(), effect);
    expect(run && run->ledCount == 5 && run->segment == 2 && run->first == 3,
           "segment 2: LEDs 4 to 8, five of them");

    // The effect names are WS2812FX's own modes at io-boards' version.
    for (const auto& [number, name] : model::ledEffectModes()) {
        std::string expected(name);
        std::transform(expected.begin(), expected.end(), expected.begin(), [](unsigned char c) {
            return c == '_' ? ' ' : static_cast<char>(std::tolower(c));
        });
        std::string actual = app::ledEffectModeName(static_cast<uint8_t>(number)).toLower().toStdString();
        expect(actual == expected, "effect " + std::to_string(number) + " is " + std::string(name) +
                                       ", WS2812FX says " + actual);
    }

    // The options as libppuc builds them.
    Value fields = Value::map();
    fields.set("reverse", Value::integer(1));
    fields.set("fadeRate", Value::integer(3));
    fields.set("size", Value::integer(2));
    expect(app::ledEffectOptions(fields) == (0x80 | (3 << 4) | (2 << 1)),
           "reverse, fade rate and size as options");

    // The LED effects' table plays its current row.
    window.selectTable(ComponentKind::LedEffect);
    settle();
    expect(window.tableEditor()->preview() && !window.tableEditor()->preview()->isHidden(),
           "the effects' table has the preview");
}

void testMonitors()
{
    // The display page's sections for people, both expert settings.
    expect(app::ComponentEditor::iniSectionTitle("Backbox") ==
                   QLatin1String("Stream the display (Remote Backbox)") &&
               app::ComponentEditor::iniSectionTitle("OutputFilters") ==
                   QLatin1String("Rounded DMD corners") &&
               app::ComponentEditor::iniSectionTitle("Attract") ==
                   QLatin1String("Attract Mode Slideshow") &&
               model::iniTier("Backbox", "Port") == model::IniTier::Expert &&
               model::iniTier("OutputFilters", "RoundedCorners") == model::IniTier::Expert,
           "Remote Backbox and Rounded DMD corners, expert settings");
    QSettings().remove(QStringLiteral("editor/allSettings"));
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    window.selectPage("monitors");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* add = window.editor()->findChild<QPushButton*>(QStringLiteral("addMonitor"));
    expect(window.editor()->shownPage() == "monitors" && add, "Displays has Monitors");
    add->click();
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    window.editor()->findChild<QPushButton*>(QStringLiteral("addMonitor"))->click();
    settle();
    const value::Value* monitors = window.game()->game().fields.find("monitors");
    expect(monitors && monitors->items().size() == 2 &&
               model::intField(monitors->items()[1], "screen") == 1,
           "two monitors, screens 0 and 1");
    // The first monitor shows PUP's backglass: with its size it is the machine's PUP layout.
    auto* table = window.editor()->findChild<QTableWidget*>(QStringLiteral("monitors"));
    auto* pup = table ? qobject_cast<QComboBox*>(table->cellWidget(0, 4)) : nullptr;
    expect(pup && pup->currentData().toString().isEmpty(), "a PUP window box, none at first");
    table->item(0, 2)->setText(QStringLiteral("1920"));
    table->item(0, 3)->setText(QStringLiteral("1080"));
    pup->setCurrentIndex(pup->findData(QStringLiteral("Backglass")));
    pup->activated(pup->currentIndex());
    settle();
    monitors = window.game()->game().fields.find("monitors");
    expect(monitors && model::textField(monitors->items()[0], "pup") == "Backglass" &&
               model::textField(monitors->items()[1], "pup").empty(),
           "the first monitor shows the backglass");
    const std::optional<runtime::PupLayout> pupLayout = runtime::machinePupLayout(*window.game());
    expect(pupLayout && pupLayout->backglass.shown && pupLayout->backglass.width == 1920 &&
               !pupLayout->topper.shown,
           "the stick export converts for a 1920 x 1080 backglass");
    // A Pi 3 or Zero 2 W needs H.264; HEVC, the default, is not written.
    auto* codec = window.editor()->findChild<QComboBox*>(QStringLiteral("pupCodec"));
    expect(codec && codec->currentIndex() == 0, "the PUP videos are for a Pi 4 or 5 at first");
    codec->setCurrentIndex(1);
    codec->activated(1);
    settle();
    expect(runtime::machinePupLayout(*window.game())->codec == runtime::PupCodec::H264,
           "H.264 for a Pi 3 or Zero 2 W");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    codec = window.editor()->findChild<QComboBox*>(QStringLiteral("pupCodec"));
    expect(codec && codec->currentIndex() == 1, "the box shows it");
    codec->setCurrentIndex(0);
    codec->activated(0);
    settle();
    expect(!window.game()->game().fields.find("pupCodec"), "back to HEVC: no field");
    window.selectPage("display:Translite");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* screen = qobject_cast<QComboBox*>(window.editor()->fieldWidget("ini.Translite.Screen"));
    expect(screen && screen->count() == 3 && screen->itemText(1).contains(QLatin1String("Backbox")),
           "the backbox screen chooses a monitor by name");
    screen->setCurrentIndex(screen->findData(QStringLiteral("0")));
    expect(test::settingAt(*window.game(), "ini.Translite.Screen")->text() == "0",
           "and writes its number");

    // An issue of the machine's on the page with its field only.
    window.applyEdit(edit::setField(*window.game(), window.game()->game().id,
                                    "ini.Runtime.DebugSwitches", value::Value::string("true")));
    window.selectPage("library");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* issues = window.editor()->findChild<QLabel*>(QStringLiteral("pageIssues"));
    expect(issues && (issues->isHidden() || !issues->text().contains(QLatin1String("Debug"))),
           "not on the library");
    window.selectPage("operation");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    issues = window.editor()->findChild<QLabel*>(QStringLiteral("pageIssues"));
    expect(issues && issues->text().contains(QLatin1String("DebugSwitches")),
           "on Operation, where it is cleared");
}

// A rule made with config-tool's Blockly: its blocks make its Lua as config-tool made it
// (Dirty Harry's Mountain Effects as they were built); a Lua changed since is an issue, made
// from the blocks again, or the rule becomes a Lua rule.
// A request to the blocks editor's page server, answered: its status and body.
std::pair<int, QByteArray> httpRequest(const QString& url, const QByteArray& post = {})
{
    QNetworkAccessManager network;
    QNetworkRequest request{QUrl(url)};
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QNetworkReply* reply = post.isNull() ? network.get(request) : network.post(request, post);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    reply->deleteLater();
    return {status, body};
}

void testBlocklyRules()
{
    const std::string blocks = R"JSON({"blocks":{"languageVersion":0,"blocks":[{"type":"ppuc_on_rules_update","id":"5TSW_6fFSqjRAzTtX0|y","x":103,"y":38,"inputs":{"DO":{"block":{"type":"controls_if","id":"Zrb.jg/1Zv.M,?ESa5aG","inputs":{"IF0":{"block":{"type":"ppuc_attract_mode","id":"./YC*/HUZWB/W`/qy6`u"}},"DO0":{"block":{"type":"ppuc_effect_trigger","id":"g|,NYchiw4!rzbzz!=}_","inputs":{"ID":{"block":{"type":"text","id":"VoR~BXQAM}mH$^@Ds;[H","fields":{"TEXT":"mountain_sky"}}},"VALUE":{"block":{"type":"math_number","id":"|-15GKqmh(1~8X5sjXYL","fields":{"NUM":1}}}}}}}}}}}]}})JSON";
    const std::string expected = "function ppuc.onRulesUpdate()\n"
                                 "  if ppuc.attractMode() then\n"
                                 "    ppuc.effectTrigger('mountain_sky', 1)\n"
                                 "  end\n"
                                 "end\n";
    const blockly::BlocklyLua::Result made = blockly::BlocklyLua::shared().generate(blocks);
    expect(made.ok && made.lua == expected, "the blocks make config-tool's Lua: " + made.error);
    expect(!blockly::BlocklyLua::shared().generate("{not json").ok, "no blocks, no Lua");

    app::MainWindow window;
    window.newProjectOf(app::MainWindow::NewPath::CustomGame);
    settle();
    const std::string variant = runtime::variants(*window.game()).front()->id;
    const std::string rule = window.addRule(variant, runtime::kRuleGame);
    window.applyEdit(edit::setField(*window.game(), rule, "editorMode", value::Value::string("blockly")));
    window.applyEdit(edit::setAttachment(*window.game(), rule, "blockly.json", blocks));
    window.applyEdit(edit::setAttachment(*window.game(), rule, "lua", "-- changed by hand\n"));
    settle();
    expect(issueListed(window, "not what its Blockly blocks make"), "a changed Lua is an issue");
    window.selectComponent(rule);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* fromBlocks = window.editor()->findChild<QPushButton*>(QStringLiteral("luaFromBlocks"));
    expect(fromBlocks != nullptr, "the rule's page offers the Lua from the blocks");
    fromBlocks->click();
    settle();
    expect(window.game()->find(rule)->attachments.at("lua") == expected &&
               !issueListed(window, "not what its Blockly blocks make"),
           "the Lua is the blocks' again");

    // The blocks editor's page: Blockly, config-tool's blocks and toolbox, the rule's blocks; a
    // text in a block that would end the page's script early does not.
    blockly::PageOptions options;
    options.blocks = QStringLiteral(R"({"blocks":{"languageVersion":0,"blocks":[{"type":"text","fields":{"TEXT":"</script>"}}]}})");
    options.ruleId = QStringLiteral("r1");
    const QString page = blockly::editorPage(options);
    expect(page.contains(QStringLiteral("window.ppucToolbox")) &&
               page.contains(QStringLiteral("ppucRegisterBlocks")) &&
               page.contains(QStringLiteral("\"rule\":\"r1\"")) &&
               page.count(QStringLiteral("</script>"), Qt::CaseInsensitive) ==
                   page.count(QStringLiteral("<script>")),
           "the editor's page has Blockly, the blocks and toolbox, and the rule's blocks");

    // The rule's page: the blocks, and their Lua to read. Without a screen (the tests) the
    // blocks are edited in a web browser, which the tool serves.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* tabs = window.editor()->findChild<QTabWidget*>(QStringLiteral("ruleTabs"));
    app::BlocklyEditor* blocksEditor = window.editor()->blocklyEditor();
    expect(tabs && blocksEditor && tabs->indexOf(blocksEditor) >= 0 &&
               window.editor()->luaEditor()->textEdit()->isReadOnly(),
           "a Blockly rule's page has the blocks and the Lua they make, only to read");
    expect(!blocksEditor->isEmbedded() &&
               window.editor()->findChild<QPushButton*>(QStringLiteral("openBlocksInBrowser")),
           "without a screen, a button opens the blocks in a web browser");
    const QString url = blocksEditor->browserUrl();
    const QString ruleQuery = QStringLiteral("?rule=") + QString::fromStdString(rule);
    expect(url.startsWith(QStringLiteral("http://127.0.0.1:")), "the tool serves the page");
    const auto [pageStatus, pageBody] = httpRequest(url);
    expect(pageStatus == 200 && pageBody.contains("mountain_sky") &&
               pageBody.contains("window.ppucEditor"),
           "the page has the rule's blocks and the editor");
    expect(httpRequest(url.left(url.lastIndexOf(QLatin1Char('/'), -2)) + QStringLiteral("/")).first == 404,
           "nothing without the tool's key");

    // A change in the browser: the blocks and the Lua they make, as one step.
    std::string changed = blocks;
    changed.replace(changed.find("mountain_sky"), 12, "valley");
    std::string changedLua = expected;
    changedLua.replace(changedLua.find("mountain_sky"), 12, "valley");
    const auto [postStatus, postBody] =
        httpRequest(url + QStringLiteral("blocks") + ruleQuery, QByteArray::fromStdString(changed));
    settle();
    const model::Component* edited = window.game()->find(rule);
    expect(postStatus == 200 && edited->attachments.at("blockly.json") == changed &&
               edited->attachments.at("lua") == changedLua &&
               window.editor()->luaEditor()->text() == QString::fromStdString(changedLua),
           "a change of the blocks in the browser is the rule's, with its Lua");
    expect(httpRequest(url + QStringLiteral("blocks?rule=other"), "{}").first == 409,
           "a page of another rule is told so");
    const QByteArray version = httpRequest(url + QStringLiteral("version") + ruleQuery).second;
    window.undo();
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.game()->find(rule)->attachments.at("blockly.json") == blocks &&
               window.game()->find(rule)->attachments.at("lua") == expected,
           "one undo takes the blocks and their Lua back");
    expect(window.editor()->blocklyEditor() == blocksEditor &&
               httpRequest(url + QStringLiteral("version") + ruleQuery).second != version &&
               httpRequest(url + QStringLiteral("blocks") + ruleQuery).second ==
                   QByteArray::fromStdString(blocks),
           "the browser's page learns of the undo from the same editor");

    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* toLua = window.editor()->findChild<QPushButton*>(QStringLiteral("makeLuaRule"));
    expect(toLua != nullptr, "and to make it a Lua rule");
    toLua->click();
    settle();
    expect(model::textField(window.game()->find(rule)->fields, "editorMode") == "lua" &&
               !blockly::isBlocklyRule(*window.game()->find(rule)),
           "a Lua rule from now on");
    expect(httpRequest(url + QStringLiteral("version") + ruleQuery).first == 410,
           "the browser's page is told the rule is no longer edited with blocks");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(!window.editor()->luaEditor()->textEdit()->isReadOnly(), "its Lua is written by hand");
    auto* toBlocks = window.editor()->findChild<QPushButton*>(QStringLiteral("useBlocks"));
    expect(toBlocks != nullptr, "its blocks are kept: back to them");
    toBlocks->click();
    settle();
    expect(blockly::isBlocklyRule(*window.game()->find(rule)), "built with blocks again");
    window.undo();
    settle();

    // A new rule built with blocks: an empty workspace, no Lua yet, and nothing to warn of.
    const std::string fresh = window.addRule(variant, runtime::kRuleGame, true);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(blockly::isBlocklyRule(*window.game()->find(fresh)) &&
               window.game()->find(fresh)->attachments.at("blockly.json") == "{}" &&
               !issueListed(window, "Blockly blocks"),
           "a new rule with blocks is a Blockly rule with an empty workspace");
    expect(window.editor()->findChild<QTabWidget*>(QStringLiteral("ruleTabs")) != nullptr,
           "its page has the blocks editor");
    // A new Lua rule, its Lua still empty, can be built with blocks instead.
    const std::string luaRule = window.addRule(variant, runtime::kRuleGame);
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* build = window.editor()->findChild<QPushButton*>(QStringLiteral("useBlocks"));
    expect(build != nullptr, "an empty Lua rule offers to build it with blocks");
    build->click();
    settle();
    expect(blockly::isBlocklyRule(*window.game()->find(luaRule)), "built with blocks, in one step");
    window.undo();
    settle();
    expect(!blockly::isBlocklyRule(*window.game()->find(luaRule)), "and undone in one");
    // The page was rebuilt each time: its row of buttons with it, not left behind on it.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->findChildren<QToolButton*>(QStringLiteral("ruleDetails")).size() == 1,
           "one Details button after the page was rebuilt");
}

// A custom game's kit add-ons on its variant's page: the project's, used by a check box, one
// undoable step each; Remove takes one no variant uses out of the project.
void testKitAddons()
{
    app::MainWindow window;
    window.newProjectOf(app::MainWindow::NewPath::CustomGame);
    settle();
    const std::string variant = runtime::variants(*window.game()).front()->id;
    window.selectComponent(variant);
    settle();
    expect(window.editor()->findChild<QGroupBox*>(QStringLiteral("kitAddons")) != nullptr,
           "a custom game's variant has the kit add-ons box");
    const auto file = [&](const std::string& path, const std::string& bytes) {
        model::Asset asset;
        asset.bytes = std::make_shared<const std::string>(bytes);
        window.applyEdit(edit::setAsset(*window.game(), path, std::move(asset)));
    };
    file("project/media/addons/test/addon.yaml", "name: test\nversion: 1.0.0\n");
    file("project/media/addons/test/0200-test.lua", "kit.test = {}\n");
    window.selectComponent(variant);
    settle();
    const auto box = [&] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return window.editor()->findChild<QCheckBox*>(QStringLiteral("useKitAddon"));
    };
    expect(box() && !box()->isChecked() && box()->text().startsWith(QStringLiteral("test 1.0.0")),
           "the project's add-on, not used yet");
    box()->click();
    settle();
    const auto used = [&] {
        return project::variantKitAddons(*window.game()->find(variant));
    };
    expect(used() == std::vector<std::string>{"test"}, "checked: the variant uses it");
    window.undo();
    settle();
    expect(used().empty(), "undone in one step");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* remove = window.editor()->findChild<QPushButton*>(QStringLiteral("removeKitAddon"));
    expect(remove != nullptr, "a Remove button");
    remove->click();
    settle();
    expect(!project::projectKitAddon(*window.game(), "test"), "removed from the project");
    window.undo();
    settle();
    expect(project::projectKitAddon(*window.game(), "test").has_value(), "and back with undo");
}

// The handbooks: the machine's page has the author's and every variant's player handbook, a
// variant's page its own; Open shows the Markdown in a window; the library names them.
void testHandbooks()
{
    app::MainWindow window;
    window.newProjectOf(app::MainWindow::NewPath::CustomGame);
    settle();
    const std::string variant = runtime::variants(*window.game()).front()->id;
    const auto buttons = [&] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return window.editor()->findChildren<QPushButton*>(QStringLiteral("openHandbook"));
    };
    window.selectComponent(variant);
    settle();
    expect(window.editor()->findChild<QGroupBox*>(QStringLiteral("handbooks")) && buttons().isEmpty(),
           "a variant without a handbook: the box says how to add one");

    const auto file = [&](const std::string& path, const std::string& bytes) {
        model::Asset asset;
        asset.bytes = std::make_shared<const std::string>(bytes);
        window.applyEdit(edit::setAsset(*window.game(), path, std::move(asset)));
    };
    const std::string player = runtime::variantFilesPrefix(variant) + "HANDBOOK.md";
    file(player, "![The cover](handbook/ramps.png)\n\n# The game\n\nShoot the **ramps**.\n\n![The ramps](handbook/ramps.png)\n\n"
                 "## Rules\n\nThe first chapter, see [A mode](#a-mode).\n\n### A mode\n\nIts text.\n\n"
                 "![Its lamps](handbook/ramps.png)\n");
    {
        QImage map(4, 6, QImage::Format_RGB32);
        map.fill(Qt::red);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        map.save(&buffer, "PNG");
        file(runtime::variantFilesPrefix(variant) + "handbook/ramps.png", png.toStdString());
    }
    file(std::string(model::kManualsFolder) + "AUTHOR.md", "# How it is made\n");
    file(std::string(model::kManualsFolder) + "notes.pdf", "%PDF-1.4");
    settle();
    expect(runtime::playerHandbook(*window.game(), variant) == player &&
               runtime::authorHandbooks(*window.game()) ==
                   std::vector<std::string>{"project/media/manuals/AUTHOR.md"},
           "the core finds the player's and the author's handbook, not the PDF");

    window.selectComponent(variant);
    settle();
    expect(buttons().size() == 1 && buttons()[0]->property("path").toString() ==
                                         QString::fromStdString(player),
           "the variant's page opens its player handbook");
    window.selectComponent(window.game()->game().id);
    window.selectPage("machine");
    settle();
    expect(buttons().size() == 2, "the machine's page: the author's and the variant's handbook");

    buttons()[1]->click();
    settle();
    auto* shownDocument = window.findChild<QDialog*>(QStringLiteral("projectDocument"));
    auto* text = shownDocument ? shownDocument->findChild<QTextBrowser*>(QStringLiteral("documentText"))
                               : nullptr;
    expect(text && text->toPlainText().contains(QStringLiteral("Shoot the ramps")),
           "Open shows the Markdown in a window of the tool");
    const QImage shownMap =
        text->document()->resource(QTextDocument::ImageResource, QUrl(QStringLiteral("handbook/ramps.png")))
            .value<QImage>();
    expect(shownMap.size() == QSize(4, 6), "a picture beside the handbook shows in its window");
    expect(shownDocument->findChild<QPushButton*>(QStringLiteral("exportPdf")),
           "the window has Export PDF");
    {
        QTemporaryDir folder;
        const QString pdf = folder.filePath(QStringLiteral("handbook.pdf"));
        expect(app::exportProjectDocumentPdf(*window.game(), player, pdf), "the handbook exports as PDF");
        QFile written(pdf);
        expect(written.open(QIODevice::ReadOnly) && written.read(5) == QByteArray("%PDF-") &&
                   written.size() > 1000,
               "the PDF is written, with its picture");
        written.seek(0);
        const QByteArray bytes = written.readAll();
        expect(bytes.count("/Type /Page\n") == 3,
               "three pages: the cover alone; the game and its first chapter (a map beside them); the "
               "section with a map");
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        // Qt 6.4 (Ubuntu 24.04's) writes no destinations at all, so its links go nowhere; 6.11
        // writes them. Which version between added them is not known.
        QByteArray target("\xfe\xff");   // the name as the PDF writes it, UTF-16 big-endian
        for (const char c : QByteArray("a-mode")) {
            target += '\0';
            target += c;
        }
        expect(bytes.contains("/Dest (" + target + ")") && bytes.contains("(" + target + ") "),
               "a link to a heading (#a-mode) jumps to it in the PDF");
#endif
        // no cover, a map in the first section: no empty first page before it
        const std::string plain = runtime::variantFilesPrefix(variant) + "PLAIN.md";
        file(plain, "# The game\n\nShoot.\n\n![The ramps](handbook/ramps.png)\n");
        const QString plainPdf = folder.filePath(QStringLiteral("plain.pdf"));
        QFile plainFile(plainPdf);
        expect(app::exportProjectDocumentPdf(*window.game(), plain, plainPdf) &&
                   plainFile.open(QIODevice::ReadOnly) &&
                   plainFile.readAll().count("/Type /Page\n") == 1,
               "a map in the first section: one page, none empty before it");
        expect(!app::exportProjectDocumentPdf(*window.game(), "project/media/none.md", pdf),
               "no PDF of a document the project does not have");
    }
    shownDocument->close();
    settle();

    int handbooks = 0;
    for (const runtime::LibraryEntry& entry : runtime::library(*window.game())) {
        handbooks += entry.role == runtime::AssetRole::Handbook ? 1 : 0;
    }
    expect(handbooks == 2, "the library names both handbooks");
}

// A custom game's Scoreboard page: the values and where they are set, the preview's arguments,
// ppuc's preview when it is there, and scoreboard.yaml edited as one undo step.
void testScoreboardPage()
{
    app::MainWindow window;
    window.newProjectOf(app::MainWindow::NewPath::CustomGame);
    settle();
    const std::string variant = runtime::variants(*window.game()).front()->id;
    const std::string prefix = runtime::variantFilesPrefix(variant) + "scoreboard/";
    const auto file = [&](const std::string& name, const std::string& bytes) {
        model::Asset asset;
        asset.bytes = std::make_shared<const std::string>(bytes);
        window.applyEdit(edit::setAsset(*window.game(), prefix + name, std::move(asset)));
    };
    window.selectComponent(variant);
    window.selectPage("scoreboard");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(window.editor()->shownPage() == "scoreboard" &&
               window.editor()->findChild<QLabel*>(QStringLiteral("noScoreboard")),
           "a custom game has the page, which says how to add a scoreboard");

    // A small layout ppuc can draw: a frame and the scores, a value of a rule, a variable.
    QImage frame(320, 180, QImage::Format_ARGB32);
    frame.fill(QColor(0x60, 0x40, 0x20));
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    frame.save(&buffer, "PNG");
    file("frame.png", std::string(png.constData(), static_cast<std::size_t>(png.size())));
    // ppuc draws only with a font: one of the system's, where there is one.
    std::string fontLine;
    for (const char* candidate : {"/System/Library/Fonts/Supplemental/Arial.ttf",
                                  "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                                  "C:/Windows/Fonts/arial.ttf"}) {
        if (const std::optional<std::string> font = io::readTextFile(candidate)) {
            file("Font.ttf", *font);
            fontLine = "  font: Font.ttf\n";
            break;
        }
    }
    file("scoreboard.yaml", R"(scoreboard:
  size: [320, 180]
  frame: frame.png
)" + fontLine + R"(  window: [40, 20, 240, 120]
  fields:
    - {type: current_score, x: 160, y: 160, size: 24, width: 200}
    - {type: text, text: "{value.charge}", x: 160, y: 10, size: 12}
    - {type: text, text: "Rank {player.rank}", x: 10, y: 10, size: 12, align: left}
)");
    const std::string rule = window.addRule(variant, runtime::kRuleGame);
    window.applyEdit(edit::setAttachment(*window.game(), rule, "lua",
                                         "kit.scoreboard.set(\"charge\", \"Full\")\n"));
    window.selectComponent(variant);
    window.selectPage("scoreboard");
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* page = window.editor()->findChild<app::ScoreboardPage*>();
    expect(page && page->facts().present && page->facts().missing.empty(),
           "the page shows the scoreboard");
    QTableWidget* values = page->valueTable();
    expect(values->rowCount() == 1 && values->item(0, 0)->text() == QLatin1String("charge") &&
               values->item(0, 1)->text() == QLatin1String("New Rule"),
           "the value and the rule that sets it");
    values->item(0, 2)->setText(QStringLiteral("Half"));
    const QStringList arguments = page->previewArguments();
    expect(arguments.join(QLatin1Char(' ')).contains(QLatin1String("--set charge=Half")) &&
               arguments.join(QLatin1Char(' ')).contains(QLatin1String("--var rank=1")) &&
               arguments.contains(QLatin1String("--free-play")),
           "the preview gets the made-up values");

    // ppuc's own preview, when it is built beside this repository (ppuc/ppuc/).
    const QString built = QString::fromStdString(
        (std::filesystem::path(PPUC_CONFIG_FIXTURES_DIR) / ".." / ".." / ".." / "ppuc" / "ppuc" /
         "ppuc-scoreboard-preview")
            .lexically_normal()
            .string());
    if (QFileInfo(built).isExecutable()) {
        QSettings().setValue(QString::fromLatin1(app::kScoreboardPreviewKey), built);
    }
    const QString program = app::findScoreboardPreview(app::RunSettings{});
    if (!fontLine.empty() && !program.isEmpty() && QFileInfo(program).isExecutable()) {
        expect(page->renderPreview(), "the preview starts");
        for (int i = 0; i < 400 && page->isRendering(); ++i) {
            QEventLoop wait;
            QTimer::singleShot(25, &wait, &QEventLoop::quit);
            wait.exec();
        }
        settle();
        expect(!page->picture()->picture().isNull() &&
                   page->picture()->picture().width() == 320,
               "ppuc drew the scoreboard");
        std::printf("scoreboard preview drawn by %s\n", program.toUtf8().constData());
    }
    QSettings().remove(QString::fromLatin1(app::kScoreboardPreviewKey));

    expect(page->findChild<QToolButton*>(QStringLiteral("playVideoModes")) != nullptr,
           "the page plays the variant's video modes in ppuc's window");

    // Full screen: drawn at the screen's size while it is open.
    page->showFullScreen(nullptr);
    settle();
    expect(page->fullScreenWindow() &&
               page->previewArguments().contains(QLatin1String("--size")),
           "the full-screen preview is drawn at the screen's size");
    page->fullScreenWindow()->close();
    settle();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    expect(!page->fullScreenWindow() && !page->previewArguments().contains(QLatin1String("--size")),
           "and closed again");

    // scoreboard.yaml edited here: one step, undone as one.
    expect(!page->applyLayout(QStringLiteral("scoreboard: [unclosed")), "no YAML, no change");
    expect(page->applyLayout(QStringLiteral("scoreboard:\n  size: [320, 180]\n  fields: []\n")),
           "applied");
    settle();
    expect(runtime::scoreboardFacts(*window.game(), variant).fields == 0, "the layout changed");
    window.undo();
    settle();
    expect(runtime::scoreboardFacts(*window.game(), variant).fields == 3, "and back with undo");

    // The video modes' window outlives the page: the project written again
    // builds the page again while ppuc-video-play (here a stand-in that
    // waits) still runs; it must not be killed, nor report to the old page.
#ifndef Q_OS_WIN
    {
        QTemporaryDir fake;
        const QString pinmame = QDir(fake.path()).filePath(QStringLiteral("ppuc-pinmame"));
        const QString play = QDir(fake.path()).filePath(QStringLiteral("ppuc-video-play"));
        for (const QString& path : {pinmame, play}) {
            QFile script(path);
            expect(script.open(QIODevice::WriteOnly), "the stand-in is written");
            script.write(path == play ? "#!/bin/sh\nsleep 2\necho closed\n" : "#!/bin/sh\n");
            script.close();
            script.setPermissions(script.permissions() | QFileDevice::ExeOwner);
        }
        app::RunSettings settings = app::loadRunSettings();
        const app::RunSettings before = settings;
        settings.ppucPinmame = pinmame;
        app::saveRunSettings(settings);
        page = window.editor()->findChild<app::ScoreboardPage*>();
        page->findChild<QToolButton*>(QStringLiteral("playVideoModes"))->click();
        QPointer<QProcess> player = page->findChild<QProcess*>(QStringLiteral("videoPlay"));
        expect(player && player->program() == play && player->waitForStarted(2000),
               "the stand-in plays the video modes");
        QPointer<app::ScoreboardPage> oldPage = page;
        window.selectComponent(runtime::variants(*window.game()).front()->id);
        window.selectPage("overview");
        settle();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        expect(oldPage.isNull(), "the page is gone");
        expect(player && player->state() != QProcess::NotRunning, "the video modes still play");
        expect(waitFor([&] { QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); return player.isNull(); }),
               "and close by themselves, the old page untouched");
        app::saveRunSettings(before);
    }
#endif
}

// Another program changes the open project folder (Claude Code, git, ppuc-config): the window
// notices it, reloads when told to, and Save asks before it writes over the change.
void testChangedOnDisk()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    test::TemporaryFolder folder;
    const std::filesystem::path projectFolder = folder.path() / "Game";
    expect(window.saveTo(projectFolder), "saved as a project folder");
    expect(!window.changedOnDisk(), "nothing changed yet");

    // The save's own writes, the table folders' too, are no other program's: the window does
    // not ask about them, even when it checks in the middle of the save (its timer, or the
    // window coming to the front, while the save handles the events).
    {
        window.applyEdit(edit::setField(*window.game(), idOf(*window.game(), ComponentKind::Switch, 22),
                                        "description", value::Value::string("Coin Door (saved here)")));
        int checks = 0;
        window.setSaveStepHook([&] {
            ++checks;
            window.checkDisk();
        });
        window.setDiskAnswer(app::MainWindow::DiskAnswer::Keep);
        const int asked = window.diskQuestions();
        expect(window.saveTo(projectFolder), "saved again");
        window.setSaveStepHook({});
        settle();
        window.checkDisk();
        expect(checks > 0, "checked during the save");
        expect(std::filesystem::is_directory(projectFolder / "tables"), "with its table folders");
        expect(window.diskQuestions() == asked && !window.changedOnDisk(),
               "the save's own writes are not asked about");
        window.setDiskAnswer(std::nullopt);
    }

    const auto changeOutside = [&](const std::string& description) {
        project::OpenResult opened = project::openProject(projectFolder);
        expect(opened.game.has_value(), "another program opens it");
        model::Game& game = *opened.game;
        game.find(idOf(game, ComponentKind::Switch, 13))
            ->fields.set("description", value::Value::string(description));
        project::SaveOptions options;
        options.author = "claude";
        expect(project::saveProject(game, projectFolder, options).ok, "and saves a change");
    };
    const auto description = [&] {
        return model::textField(
            window.game()->find(idOf(*window.game(), ComponentKind::Switch, 13))->fields,
            "description");
    };

    changeOutside("Start (changed outside)");
    expect(window.changedOnDisk(), "the window notices the change");
    window.setDiskAnswer(app::MainWindow::DiskAnswer::Keep);
    const int beforeOutside = window.diskQuestions();
    window.checkDisk();
    expect(window.diskQuestions() == beforeOutside + 1, "and asks about it");
    expect(description() != "Start (changed outside)", "kept: this window's version stays");
    window.setDiskAnswer(app::MainWindow::DiskAnswer::Cancel);
    expect(!window.saveTo(projectFolder), "Save asks first, and Cancel saves nothing");
    window.setDiskAnswer(app::MainWindow::DiskAnswer::Reload);
    window.checkDisk();
    expect(description() != "Start (changed outside)",
           "a change kept once is not asked about again");
    expect(window.reloadFromDisk() && description() == "Start (changed outside)" &&
               !window.changedOnDisk() && !window.isModified(),
           "reloaded: the change is in the window");

    changeOutside("Start (changed again)");
    window.setDiskAnswer(app::MainWindow::DiskAnswer::Reload);
    window.checkDisk();
    expect(description() == "Start (changed again)", "Reload takes a new change");

    changeOutside("Start (overwritten)");
    window.setDiskAnswer(app::MainWindow::DiskAnswer::Overwrite);
    expect(window.saveTo(projectFolder) && !window.changedOnDisk(),
           "Save Over Them writes this window's version");
    project::OpenResult again = project::openProject(projectFolder);
    expect(again.game &&
               model::textField(again.game->find(idOf(*again.game, ComponentKind::Switch, 13))
                                    ->fields,
                                "description") == "Start (changed again)",
           "the folder has this window's version");
    window.setDiskAnswer(std::nullopt);
}

// Run: the arguments, a macOS .app's executable, and the window that runs a program.
void testRunHelpers()
{
    using app::Connection;
    expect(app::ppucArguments("/g", Connection::Boards, "/dev/cu.usbserial-1") ==
                   QStringList({"--game", "/g", "-s", "/dev/cu.usbserial-1"}) &&
               app::ppucArguments("/g", Connection::Boards, "") == QStringList({"--game", "/g"}) &&
               app::ppucArguments("/g", Connection::Bench, "x") ==
                   QStringList({"--game", "/g", "--bench"}) &&
               app::ppucArguments("/g", Connection::None, "x") ==
                   QStringList({"--game", "/g", "--no-serial"}),
           "ppuc-pinmame's arguments for the boards, the desk and none");
    expect(app::ppucArguments("/g", Connection::Boards, "", {"--debug-switches", "--coil-test"}) ==
               QStringList({"--game", "/g", "--debug-switches", "--coil-test"}),
           "the diagnostics chosen for one run come last");
    expect(app::vpxArguments("/t/Dirty Harry.vpx") == QStringList({"-Play", "/t/Dirty Harry.vpx"}),
           "VPX plays the table");
    expect(app::vpxArguments("/t/T.vpx", "/p") == QStringList({"-PrefPath", "/p", "-Play", "/t/T.vpx"}),
           "with its settings folder when there is one");

    test::TemporaryFolder folder;
    const std::filesystem::path bundle = folder.path() / "VPinballX_GL.app" / "Contents" / "MacOS";
    std::filesystem::create_directories(bundle);
#ifdef Q_OS_WIN
    // Windows runs a file by its extension: there the bundle's one executable is found instead
    // of the one named after it.
    const std::filesystem::path binary = bundle / "VPinballX_GL.exe";
#else
    const std::filesystem::path binary = bundle / "VPinballX_GL";
#endif
    expect(io::writeTextFile(binary, "#!/bin/sh\n"), "a fake executable");
    std::filesystem::permissions(binary, std::filesystem::perms::owner_all);
    // The same file either way; on Windows std::filesystem writes backslashes, the bundle's
    // inside is joined with slashes.
    expect(QDir::fromNativeSeparators(app::appExecutable(
               QString::fromStdString((folder.path() / "VPinballX_GL.app").string()))) ==
               QDir::fromNativeSeparators(QString::fromStdString(binary.string())),
           "a .app is its executable inside");
    expect(QDir::fromNativeSeparators(app::appExecutable(
               QString::fromStdString((folder.path() / "VPinballX_GL.app").string()) +
               QLatin1Char('/'))) ==
               QDir::fromNativeSeparators(QString::fromStdString(binary.string())),
           "a .app chosen as a folder, with its slash, is its executable inside too");
    app::RunSettings settings;
    settings.vpx = QString::fromStdString((folder.path() / "VPinballX_GL.app").string());
    expect(QDir::fromNativeSeparators(app::findVpx(settings)) ==
               QDir::fromNativeSeparators(QString::fromStdString(binary.string())),
           "the set one wins");
    expect(app::isRunnable(settings.vpx) &&
               app::isRunnable(QString::fromStdString(binary.string())) &&
               !app::isRunnable(QString::fromStdString((folder.path() / "missing").string())) &&
               !app::isRunnable(QString()),
           "a program runs when it is an executable or an .app with one");
    settings.ppucPinmame = QString::fromStdString((folder.path() / "missing").string());
    expect(app::findPpucPinmame(settings) == settings.ppucPinmame &&
               !app::isRunnable(app::findPpucPinmame(settings)),
           "a set ppuc-pinmame that is gone is shown as set, and Play waits for another");
    settings.vpx = QString::fromStdString((folder.path() / "Gone.app").string());
    expect(!app::isRunnable(app::findVpx(settings)),
           "so does a set Visual Pinball X that is gone");

    auto* window = new app::RunWindow(QStringLiteral("echo"));
#ifdef Q_OS_WIN
    // echo is a command of cmd's there, not a program.
    window->start(QStringLiteral("cmd.exe"),
                  {QStringLiteral("/c"), QStringLiteral("echo"), QStringLiteral("hello from ppuc")});
#else
    window->start(QStringLiteral("/bin/echo"), {QStringLiteral("hello from ppuc")});
#endif
    expect(window->process()->waitForFinished(5000), "the program ran");
    settle();
    expect(window->log().contains(QLatin1String("hello from ppuc")) && !window->isRunning(),
           "what it wrote is shown");
    window->close();
    settle();
}

// Several projects in one window, closing one, and opening them again at the next start.
void testSeveralProjects()
{
    test::TemporaryFolder folder;
    const std::filesystem::path first = folder.path() / "first.ppuc";
    const std::filesystem::path second = folder.path() / "second.ppuc";
    {
        app::MainWindow maker;
        expect(maker.openPath(QString::fromStdString(test::fixture("minimal-game").string())) &&
                   maker.saveTo(first),
               "the first project is saved");
        expect(maker.closeProject(0, false) && maker.projectCount() == 0, "and closed");
        expect(maker.openPath(QString::fromStdString(test::fixture("minimal-game").string())) &&
                   maker.saveTo(second),
               "the second project is saved");
    }

    app::MainWindow window;
    window.setSessionEnabled(true);
    expect(window.openPath(QString::fromStdString(first.string())) &&
               window.openPath(QString::fromStdString(second.string())),
           "both open");
    settle();
    expect(window.projectCount() == 2 && window.activeProject() == 1 &&
               window.tree()->topLevelItemCount() == 2,
           "two projects, each with a root; the last opened is active");

    // An edit and its undo belong to the project they were made in.
    const std::string flipper = idOf(*window.game(), ComponentKind::Output, 45);
    window.selectComponent(flipper);
    settle();
    field<QSpinBox>(window, "maxPulseTime")->setValue(33);
    expect(window.isModified(), "the second is modified");
    window.activateProject(0);
    settle();
    expect(window.activeProject() == 0 && !window.isModified() &&
               fieldOf(*window.game(), idOf(*window.game(), ComponentKind::Output, 45),
                       "maxPulseTime") != 33,
           "the first is not");
    window.activateProject(1);
    settle();
    expect(window.isModified() && fieldOf(*window.game(), flipper, "maxPulseTime") == 33,
           "the second keeps its edit");
    window.undo();
    settle();
    expect(!window.isModified(), "and undoes it");

    // A file that is open already is selected, not opened twice.
    expect(window.openPath(QString::fromStdString(first.string())) &&
               window.projectCount() == 2 && window.activeProject() == 0,
           "opening the first again selects it");

    // Back across projects.
    window.selectPage("tilt");
    window.activateProject(1);
    settle();
    window.goBack();
    settle();
    expect(window.activeProject() == 0 && window.editor()->shownPage() == "tilt",
           "back goes to the other project");

    // The session: the open files, the active one; opened again by the next window.
    window.activateProject(1);
    settle();
    {
        app::MainWindow next;
        next.setSessionEnabled(true);
        next.restoreSession();
        settle();
        expect(next.projectCount() == 2 && next.activeProject() == 1,
               "the next start opens both again, the active one active");
    }

    // Closing one: it leaves the tree, the other is active.
    expect(window.closeProject(1, false), "closed");
    settle();
    expect(window.projectCount() == 1 && window.activeProject() == 0 &&
               window.tree()->topLevelItemCount() == 1 && window.game() != nullptr,
           "one project left, active");
    {
        app::MainWindow next;
        next.setSessionEnabled(true);
        next.restoreSession();
        expect(next.projectCount() == 1, "the closed one is not opened again");
    }
    // A project folder moved away (into a repository's subfolder): what is left at the old
    // place is no project, and the next start passes over it instead of importing it as a game
    // folder that has no io-boards.yaml.
    {
        test::TemporaryFolder moved;
        expect(io::writeTextFile(moved.path() / "README.md", "# A repository\n"), "written");
        QSettings settings;
        const QVariant before = settings.value(QStringLiteral("session/projects"));
        settings.setValue(QStringLiteral("session/projects"),
                          QStringList{QString::fromStdString(moved.path().string())});
        app::MainWindow next;
        next.setSessionEnabled(true);
        next.restoreSession();
        settle();
        bool complained = false;
        for (const QMessageBox* box : next.findChildren<QMessageBox*>()) {
            complained = complained || box->isVisible();
        }
        expect(next.projectCount() == 0 && !complained &&
                   next.statusBar()->currentMessage().contains(
                       QString::fromStdString(moved.path().filename().string())),
               "a project folder moved away is passed over, and the status bar names it");
        expect(settings.value(QStringLiteral("session/projects")).toStringList().isEmpty(),
               "and forgotten");
        settings.setValue(QStringLiteral("session/projects"), before);
    }
    expect(window.closeProject(0, false) && window.projectCount() == 0 && !window.game() &&
               window.tree()->topLevelItemCount() == 0,
           "the last one closed: an empty window");
}

// From VPX Table... (app/VpxTableImport.h): the dialog lists the game's devices the table has,
// leaves a far one unticked, and takes the picture and the positions as one step.
void testVpxTableImport()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    test::TemporaryFolder folder;
    const std::filesystem::path picture = folder.path() / "pf.png";
    QImage image(100, 3000, QImage::Format_ARGB32);
    image.fill(Qt::darkGreen);
    {
        QPainter hole(&image);  // a hole, white where it is transparent
        hole.setCompositionMode(QPainter::CompositionMode_Source);
        hole.fillRect(0, 0, 40, 60, QColor(255, 255, 255, 0));
    }
    expect(image.save(QString::fromStdString(picture.string())), "a picture of the playfield");

    // Switch 111 is where the game has it; 112 far away.
    std::string eosId;
    for (const model::Component* sw : window.game()->ofKind(model::ComponentKind::Switch)) {
        if (model::intField(sw->fields, "number") == 111) {
            eosId = sw->id;
        }
        if (model::intField(sw->fields, "number") == 112) {
            window.applyEdit(edit::setField(*window.game(), sw->id, "playfield",
                                            wizard::positionToValue({0.1, 0.1})));
        }
    }
    vpx::UnpackedTable table;
    table.right = 1000;
    table.bottom = 2000;
    table.image = picture;
    table.devices = {{vpx::DeviceKind::Switch, 111, {"sw111"}, {0.7, 0.2}, true},
                     {vpx::DeviceKind::Switch, 112, {"sw112"}, {0.9, 0.9}, false},
                     {vpx::DeviceKind::Lamp, 99, {"l99"}, {0.5, 0.5}, false}};
    table.unassignedLights = {"gi1"};
    app::VpxTableImportDialog dialog(window.game(), table, QStringLiteral("table.vpx"));
    expect(dialog.devices()->rowCount() == 2, "the two switches the game has");
    auto rowOf = [&](const QString& number) -> QTableWidgetItem* {
        for (int r = 0; r < dialog.devices()->rowCount(); ++r) {
            if (dialog.devices()->item(r, 0)->text().contains(number)) {
                return dialog.devices()->item(r, 0);
            }
        }
        return nullptr;
    };
    expect(rowOf(QStringLiteral(" 111:")) && rowOf(QStringLiteral(" 111:"))->checkState() == Qt::Checked,
           "a new position is ticked");
    expect(rowOf(QStringLiteral(" 112:")) && rowOf(QStringLiteral(" 112:"))->checkState() == Qt::Unchecked,
           "a far one is not");
    expect(dialog.pictureTarget()->count() == 2 + static_cast<int>(runtime::variants(*window.game()).size()),
           "the machine, each variant, nothing");
    expect(dialog.picturePath() == runtime::kPlayfieldPicture, "the machine's picture first");
    dialog.pictureTarget()->setCurrentIndex(1);
    const std::string variant = runtime::variants(*window.game()).front()->id;
    expect(dialog.picturePath() == runtime::variantFilesPrefix(variant) + runtime::kPlayfieldPicture,
           "a variant's own picture");
    dialog.pictureTarget()->setCurrentIndex(0);

    // Lamp 99 the game has not: offered to be created, ticked; unticked by its kind, nothing.
    expect(dialog.newDevices() && dialog.newDevices()->rowCount() == 1 &&
               dialog.newDevices()->item(0, 0)->checkState() == Qt::Checked &&
               dialog.devicesToCreate().size() == 1,
           "the table's lamp 99, to be created");
    dialog.createKind(vpx::DeviceKind::Lamp)->setChecked(false);
    expect(dialog.devicesToCreate().empty() && dialog.newDevices()->item(0, 0)->checkState() == Qt::Unchecked,
           "a kind unticked at once: nothing to create");

    window.applyEdit(dialog.command());
    const model::Component* eos = window.game()->find(eosId);
    expect(eos && model::fieldAt(eos->fields, "playfield.x") &&
               model::fieldAt(eos->fields, "playfield.x")->text() == "0.7",
           "switch 111 placed");
    const auto asset = std::find_if(window.game()->assets().begin(), window.game()->assets().end(),
                                    [](const model::Asset& a) { return a.path == runtime::kPlayfieldPicture; });
    expect(asset != window.game()->assets().end() && asset->bytes, "the machine's playfield picture");
    QImage taken;
    taken.loadFromData(reinterpret_cast<const uchar*>(asset->bytes->data()),
                       static_cast<int>(asset->bytes->size()));
    expect(taken.height() == app::kMaxPictureHeight && !taken.hasAlphaChannel(),
           "scaled to 2048 high, without alpha: " + std::to_string(taken.height()));
    expect(qGray(taken.pixel(5, 5)) < 10, "a hole is black");

    {
        bool lamp99 = false;
        for (const model::Component& component : window.game()->components()) {
            lamp99 = lamp99 || (component.kind == model::ComponentKind::Output &&
                                model::intField(component.fields, "number") == 99);
        }
        expect(!lamp99, "unticked: not created");
    }

    // Created: a switch and a coil, with the names as changed in the dialog, one step.
    {
        vpx::UnpackedTable missing;
        missing.right = 1000;
        missing.bottom = 2000;
        vpx::TableDevice trough{vpx::DeviceKind::Coil, 41, {"TroughKicker"}, {0.5, 0.05}, true};
        trough.name = "SolTrough";
        trough.partTypes = {"kicker"};
        vpx::TableDevice ramp{vpx::DeviceKind::Switch, 301, {"sw301"}, {0.3, 0.6}, true};
        ramp.name = "sw301";
        missing.devices = {ramp, trough};
        app::VpxTableImportDialog create(window.game(), missing, QStringLiteral("table.vpx"));
        expect(create.newDevices()->rowCount() == 2 &&
                   create.newDevices()->item(1, 1)->text() == QLatin1String("Trough") &&
                   create.newDevices()->item(0, 1)->text() == QLatin1String("Switch 301"),
           "the names proposed");
        create.newDevices()->item(0, 1)->setText(QStringLiteral("Ramp Entry"));
        create.pictureTarget()->setCurrentIndex(create.pictureTarget()->count() - 1);
        const auto notes = create.findChild<QLabel*>(QStringLiteral("vpxNotes"));
        expect(notes && notes->text().contains(QLatin1String("2 of the table's 2 devices")), "the note counts them");
        const std::size_t before = window.game()->components().size();
        window.applyEdit(create.command());
        settle();
        const model::Component* sw = nullptr;
        const model::Component* coil = nullptr;
        for (const model::Component& component : window.game()->components()) {
            if (model::intField(component.fields, "number") == 301 && component.kind == model::ComponentKind::Switch) {
                sw = &component;
            }
            if (model::intField(component.fields, "number") == 41 && component.kind == model::ComponentKind::Output) {
                coil = &component;
            }
        }
        expect(window.game()->components().size() == before + 2 && sw &&
                   model::textField(sw->fields, "description") == "Ramp Entry" && coil &&
                   model::textField(coil->fields, "description") == "Trough" &&
                   model::intField(coil->fields, "maxPulseTime") == 0 && !coil->fields.find("board"),
               "created with the names as they stood, on no board, the coil unbounded");
        window.undo();
        settle();
        expect(window.game()->components().size() == before, "one step for Undo");
    }

    // The playfield page shows it first.
    app::PlayfieldPage page(window.game(), [&window](edit::Command command) {
        window.applyEdit(std::move(command));
    });
    expect(!page.pictures().empty() && page.pictures().front() == runtime::kPlayfieldPicture,
           "the playfield picture is the page's first");
    expect(runtime::playfieldDocument(runtime::resolveDefault(*window.game())).find("switches"),
           "and playfield.yaml has the switch");

    // A variant's own picture: chosen first in the dialog from its page, first on its page, not
    // on the machine's.
    app::VpxTableImportDialog own(window.game(), table, QStringLiteral("table.vpx"), nullptr, variant);
    const std::string ownPath = runtime::variantFilesPrefix(variant) + runtime::kPlayfieldPicture;
    expect(own.picturePath() == ownPath, "the variant's page takes the variant's picture");
    own.takePositions()->setChecked(false);
    window.applyEdit(own.command());
    app::PlayfieldPage variantPage(window.game(), [&window](edit::Command command) {
        window.applyEdit(std::move(command));
    }, nullptr, variant);
    expect(variantPage.pictures().front() == ownPath, "the variant's page shows its own first");
    variantPage.resize(900, 640);
    variantPage.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-playfield.png").string()));
    app::PlayfieldPage machinePage(window.game(), [&window](edit::Command command) {
        window.applyEdit(std::move(command));
    });
    const std::vector<std::string> machinePictures = machinePage.pictures();
    expect(std::find(machinePictures.begin(), machinePictures.end(), ownPath) == machinePictures.end(),
           "the machine's page leaves the variant's out");
}

// The GI from a table: its strings matched with the game's GI LEDs, effects not ticked; the GI
// LEDs on the playfield page under GI, coloured by their string, placed one by one.
void testGiImport()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    const std::string board = window.game()->ofKind(model::ComponentKind::Board).front()->id;
    std::string ledString;
    window.applyEdit(edit::addComponent(*window.game(), model::ComponentKind::LedString, board, &ledString));
    std::vector<std::string> leds;
    for (int i = 0; i < 3; ++i) {
        std::string led;
        window.applyEdit(edit::addComponent(*window.game(), model::ComponentKind::Led, ledString, &led));
        Value fields = window.game()->find(led)->fields;
        fields.set("ledRole", Value::string("gi"));
        fields.set("number", Value::integer(5));
        fields.set("ledNumber", Value::integer(i));
        fields.set("description", Value::string("GI Bottom " + std::to_string(i + 1)));
        window.applyEdit(edit::setFields(*window.game(), led,
                                         {{"ledRole", *fields.find("ledRole")},
                                          {"number", *fields.find("number")},
                                          {"ledNumber", *fields.find("ledNumber")},
                                          {"description", *fields.find("description")}}));
        leds.push_back(led);
    }
    settle();

    vpx::UnpackedTable table;
    table.right = 1000;
    table.bottom = 2000;
    vpx::GiGroup bottom;
    bottom.name = "gistring1";
    bottom.wpc = 4;
    bottom.bulbs = {{{"gi1", "Gi28"}, {0.2, 0.2}, false}, {{"gi2"}, {0.8, 0.2}, false}, {{"Glow"}, {0.5, 0.5}, true}};
    vpx::GiGroup loose;
    loose.bulbs = {{{"gi50"}, {0.5, 0.9}, false}};
    table.gi = {bottom, loose};
    app::VpxTableImportDialog dialog(window.game(), table, QStringLiteral("table.vpx"));
    expect(dialog.giBulbs() && dialog.giBulbs()->rowCount() == 4 &&
               dialog.giBulbs()->item(0, 0)->checkState() == Qt::Checked &&
               dialog.giBulbs()->item(2, 0)->checkState() == Qt::Unchecked,
           "the GI bulbs, an effect not ticked");
    expect(dialog.giString(0)->currentData().toInt() == 5 && dialog.giString(1)->currentData().toInt() == 0,
           "the script's WPC GI 4 is the game's string 5; a string without a number not taken");
    expect(dialog.giPlacements().size() == 2 && dialog.giPlacements()[0].componentId == leds[0] &&
               dialog.giBulbs()->item(0, 2)->text().contains(QLatin1String("LED 1")),
           "the two bulbs to the first two LEDs of the string");
    dialog.giBulbs()->item(2, 0)->setCheckState(Qt::Checked);
    expect(dialog.giPlacements().size() == 3, "the effect ticked: a bulb for the third LED");
    dialog.giBulbs()->item(2, 0)->setCheckState(Qt::Unchecked);
    dialog.giString(0)->setCurrentIndex(dialog.giString(0)->findData(0));
    expect(dialog.giPlacements().empty(), "a string not taken places nothing");
    dialog.giString(0)->setCurrentIndex(dialog.giString(0)->findData(5));
    dialog.pictureTarget()->setCurrentIndex(dialog.pictureTarget()->count() - 1);
    window.applyEdit(dialog.command());
    settle();
    const Value* x = model::fieldAt(window.game()->find(leds[1])->fields, "playfield.x");
    expect(x && x->text() == "0.8" && !window.game()->find(leds[2])->fields.find("playfield"),
           "the GI LEDs placed where the bulbs are, the third not");

    // The playfield page, under GI: the string with its bulbs, a sun in its colour each.
    app::PlayfieldPage page(window.game(), [&window](edit::Command command) {
        window.applyEdit(std::move(command));
    });
    page.resize(900, 640);
    page.setShow(app::PlayfieldPage::Show::Gi);
    expect(page.devices()->topLevelItemCount() == 1 && page.devices()->topLevelItem(0)->childCount() == 3 &&
               page.devices()->topLevelItem(0)->text(0).contains(QLatin1String("GI string 5")),
           "one GI string, its three LEDs below it");
    const std::vector<app::PlayfieldCanvas::Dot>& dots = page.canvas()->dots();
    expect(dots.size() == 2 && dots[0].marker == app::PlayfieldCanvas::Marker::Gi &&
               dots[0].color == app::PlayfieldCanvas::giColor(5) && dots[0].id != dots[1].id,
           "two bulbs, each a dot of its own in its string's colour");
    page.devices()->setCurrentItem(page.devices()->topLevelItem(0));
    Q_EMIT page.canvas()->placeRequested(0.4, 0.4);
    settle();
    expect(window.game()->find(leds[2])->fields.find("playfield") &&
               window.game()->find(leds[0])->fields.find("playfield") &&
               model::fieldAt(window.game()->find(leds[0])->fields, "playfield.x")->text() == "0.2",
           "the string chosen: its next bulb not placed is placed, the others stay");
}

// Run -> Rules on the Playfield: the modes of a variant's Lua and the lamps they light, with a
// stand-in for PPUC's kit.
// File -> Work on Rules Together: what each step says for a project in no repository, then in one.
void testCollaboration()
{
    test::TemporaryFolder folder;
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the minimal game opens");
    model::Game game = *window.game();
    app::CollaborationWindow::Project shown{&game, std::nullopt};
    std::string made;
    bool withoutPacks = false;
    const std::filesystem::path zip = folder.path() / "small.zip";
    io::writeTextFile(zip, "zip");
    app::CollaborationWindow view(
        [&shown] { return shown; },
        [&](const std::string& id, bool small) -> std::optional<std::filesystem::path> {
            made = id;
            withoutPacks = small;
            return zip;
        });
    auto* package = view.findChild<QPushButton*>(QStringLiteral("package"));
    auto* invite = view.findChild<QPushButton*>(QStringLiteral("invite"));
    auto* address = view.findChild<QLineEdit*>(QStringLiteral("address"));
    auto* commands = view.findChild<QPlainTextEdit*>(QStringLiteral("commands"));
    auto* invitation = view.findChild<QPlainTextEdit*>(QStringLiteral("invitation"));
    expect(package && invite && address && commands && invitation, "the window's parts");
    expect(!package->isEnabled() && !invite->isEnabled(), "nothing to share before it is saved");

    std::string variantId;
    for (const model::Component* variant : window.game()->ofKind(ComponentKind::Variant)) {
        value::Value& fields = game.find(variant->id)->fields;
        value::Value ini = fields.find("ini") ? *fields.find("ini") : value::Value::map();
        value::Value section = ini.find("Game") ? *ini.find("Game") : value::Value::map();
        section.set("Engine", value::Value::string("script"));
        ini.set("Game", section);
        fields.set("ini", ini);
        variantId = variant->id;
    }
    const std::filesystem::path project = folder.path() / "Game";
    std::filesystem::create_directories(project);
    shown.folder = project;
    view.refresh();
    expect(package->isEnabled() && !invite->isEnabled() &&
               commands->toPlainText().contains(QStringLiteral("git init")),
           "a project in no repository: the commands to make one");
    address->setText(QStringLiteral("https://github.com/owner/game.git"));
    expect(invite->isEnabled() &&
               commands->toPlainText().contains(
                   QStringLiteral("git remote add origin https://github.com/owner/game.git")) &&
               invitation->toPlainText().contains(QStringLiteral("https://github.com/owner/game")),
           "the address typed is in the commands and in the text for the others");

    std::filesystem::create_directories(project / ".git");
    io::writeTextFile(project / ".git/config",
                      "[remote \"origin\"]\n\turl = git@github.com:owner/other.git\n");
    view.refresh();
    expect(address->text() == QStringLiteral("https://github.com/owner/other") &&
               address->isReadOnly() && commands->isHidden(),
           "a repository with an origin: its page, and no commands");
    package->click();
    expect(made == variantId && withoutPacks &&
               view.findChild<QLabel*>(QStringLiteral("packageFile"))
                   ->text()
                   .contains(QStringLiteral("small.zip")),
           "the package of the custom game, the small one, and where it is");
    // For the eye: PPUC_CONFIG_COLLABORATION_OUT names the picture.
    const QString out = qEnvironmentVariable("PPUC_CONFIG_COLLABORATION_OUT");
    if (!out.isEmpty()) {
        view.resize(760, 1750);
        view.show();
        settle();
        view.grab().save(out);
        view.hide();
    }
    invitation->selectAll();
    invitation->insertPlainText(QStringLiteral("My own text"));
    view.refresh();
    expect(invitation->toPlainText() == QStringLiteral("My own text"), "the user's text stays");
}

void testRulesPlayfield()
{
    test::TemporaryFolder folder;
    expect(io::writeTextFile(folder.path() / "0100-kit.lua", R"(
kit = {modes = {}, shots = {define = function() end}}
local all, on = {}, {}
function kit.mode(def) all[def.name] = def; def.config = def.config or {}; return def end
function kit.modes.start(name) on[name] = true; ppuc.setLamp(all[name].lamp, 1) end
function kit.modes.running(name) return on[name] == true end
function kit.modes.list() local o = {} for n in pairs(on) do o[#o + 1] = n end return o end
function kit.modes.lampClaims(n)
  for name in pairs(on) do if all[name].lamp == n then return {{mode = all[name]}} end end
  return {}
end
)"),
           "a kit");
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    std::string led;
    int lamp = 0;
    for (const model::Component* component : window.game()->ofKind(ComponentKind::Led)) {
        if (led.empty() && !model::lampsOf(*component).empty()) {
            led = component->id;
            lamp = static_cast<int>(model::lampsOf(*component).front());
        }
    }
    const std::vector<const model::Component*> rules =
        window.game()->ofKind(ComponentKind::Rule);
    expect(!led.empty() && !rules.empty(), "the minimal game has a lamp and a rule");
    model::Game game = *window.game();
    value::Value place = value::Value::map();
    place.set("x", value::Value::plain("0.5"));
    place.set("y", value::Value::plain("0.5"));
    game.find(led)->fields.set("playfield", place);
    const std::string ruleId = rules.front()->id;
    const std::string lua = "kit.mode{name = 'river', group = 'shell', lamp = " +
                            std::to_string(lamp) + ", config = {time = 30}}\n";
    game.find(ruleId)->attachments["lua"] = lua;

    for (const model::Component* variant : window.game()->ofKind(ComponentKind::Variant)) {
        value::Value& fields = game.find(variant->id)->fields;
        value::Value ini = fields.find("ini") ? *fields.find("ini") : value::Value::map();
        value::Value section = ini.find("Game") ? *ini.find("Game") : value::Value::map();
        section.set("Engine", value::Value::string("script"));
        ini.set("Game", section);
        fields.set("ini", ini);
    }

    app::RulesPlayfieldWindow view([&game]() -> const model::Game* { return &game; });
    view.setKitFolder(folder.path());
    view.refresh();
    view.show();
    settle();
    auto* modes = view.findChild<QTreeWidget*>(QStringLiteral("modes"));
    expect(modes && modes->topLevelItemCount() == 3 && modes->topLevelItem(2)->childCount() == 1 &&
               modes->topLevelItem(2)->child(0)->text(0) == QLatin1String("River"),
           "the attract mode, a game, and the mode in its group");
    modes->setCurrentItem(modes->topLevelItem(2)->child(0));
    settle();
    expect(view.shownMode() == "river", "choosing a mode shows it");
    auto* canvas = view.findChild<app::PlayfieldCanvas*>(QStringLiteral("rulesCanvas"));
    const auto lit = [&] {
        for (const app::PlayfieldCanvas::Dot& dot : canvas->dots()) {
            if (dot.id == led) {
                return !dot.faded;
            }
        }
        return false;
    };
    expect(lit(), "its lamp is lit on the playfield");
    auto* text = view.findChild<QPlainTextEdit*>(QStringLiteral("lua"));
    expect(text && text->toPlainText() == QString::fromStdString(lua), "its rule's Lua");
    expect(view.findChild<QTextBrowser*>(QStringLiteral("details"))
               ->toPlainText().contains(QLatin1String("30")),
           "its values");

    // The rule edited: a second mode, and the one shown stays. Then an error.
    game.find(ruleId)->attachments["lua"] = lua + "kit.mode{name = 'pier', lamp = 1}\n";
    view.refresh();
    expect(view.shownMode() == "river" && view.preview()->modes().size() == 2 &&
               modes->topLevelItemCount() == 4,
           "the window follows the rules");
    game.find(ruleId)->attachments["lua"] = lua + "kit.mode{\n";
    view.refresh();
    auto* problems = view.findChild<QListWidget*>(QStringLiteral("problems"));
    expect(problems && problems->count() == 1 && !problems->isHidden(), "a broken rule is listed");
    std::string opened;
    QObject::connect(&view, &app::RulesPlayfieldWindow::openRequested, &view,
                     [&opened](const std::string& id, int) { opened = id; });
    Q_EMIT problems->itemActivated(problems->item(0));
    expect(opened == ruleId, "and opens");

    // Without the kit it says so.
    view.setKitFolder(folder.path() / "none");
    view.refresh();
    expect(!view.findChild<QLabel*>(QStringLiteral("notice"))->isHidden(), "no kit: a notice");

    window.showRulesPlayfield();
    settle();
    expect(window.findChild<app::RulesPlayfieldWindow*>(QStringLiteral("rulesPlayfield")),
           "Run -> Rules on the Playfield opens its window");
}

// A project's modes as pictures, for the eye: PPUC_CONFIG_RULES_PROJECT, _KIT, _MODES (names with
// commas) and _OUT.
void pictureRulesPlayfield()
{
    const QString project = qEnvironmentVariable("PPUC_CONFIG_RULES_PROJECT");
    if (project.isEmpty()) {
        return;
    }
    const project::OpenResult opened =
        project::openProject(std::filesystem::path(project.toStdString()));
    expect(opened.game.has_value(), "the project opens");
    app::RulesPlayfieldWindow view([&]() -> const model::Game* { return &*opened.game; });
    view.setKitFolder(qEnvironmentVariable("PPUC_CONFIG_RULES_KIT").toStdString());
    view.refresh();
    view.resize(1500, 950);
    view.show();
    for (const QString& mode :
         qEnvironmentVariable("PPUC_CONFIG_RULES_MODES").split(QLatin1Char(','))) {
        view.showMode(mode.toStdString());
        view.advance(1000);
        settle();
        view.grab().save(qEnvironmentVariable("PPUC_CONFIG_RULES_OUT") + QStringLiteral("/rules-") +
                         mode + QStringLiteral(".png"));
    }
}

// The Virtual Machine: three views of one run of the board simulator, fed here with lines of
// its state API as ppuc-io-sim writes them (no processes).
void testVirtualMachine()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    window.showVirtualMachine();
    settle();
    auto* vm = window.findChild<app::VirtualMachineWindow*>(QStringLiteral("virtualMachine"));
    expect(vm && vm->isVisible(), "Run -> Virtual Machine opens its window");
    expect(vm->tabs()->count() == 3, "playfield, wiring and timeline are tabs of one window");
    expect(vm->variantBox()->count() > 0 || vm->modeBox()->count() == 3, "the modes and variants");

    std::string button;
    std::string coil;
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Switch)) {
        if (model::intField(device->fields, "number") == 112) {
            button = device->id;
        }
    }
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Output)) {
        if (model::intField(device->fields, "number") == 45) {
            coil = device->id;
        }
    }
    const char* const lines[] = {
        R"({"seq":1,"t":0.01,"board":2,"ev":"board","address":2,"type":"IO_16_8_1","fw":"0.4.0","pio":"fifo","diodes":true})",
        R"({"seq":2,"t":0.02,"board":2,"ev":"boardState","type":"IO_16_8_1","state":"running","lastStart":"power-on"})",
        R"({"seq":3,"t":0.5,"board":2,"ev":"wiring","switches":[112,111],"outputs":[{"pin":19,"number":45,"role":"coil","power":255,"minPulseTime":0,"maxPulseTime":40,"holdPower":0,"fastSwitch":112}],"lamps":[]})",
        R"({"seq":4,"t":1.0,"board":2,"ev":"switch","number":112,"closed":true,"pin":3})",
        R"({"seq":5,"t":1.0003,"board":2,"ev":"pin","pin":19,"value":255,"range":255,"role":"coil","number":45})",
    };
    for (const char* line : lines) {
        vm->session()->feed(line);
    }
    settle();
    expect(vm->map()->isActive(vm->state(), button) && vm->map()->isActive(vm->state(), coil),
           "the pressed switch and the coil it fired are live");
    auto* journal = vm->findChild<QTreeWidget*>(QStringLiteral("journal"));
    expect(journal && journal->topLevelItemCount() == 3, "the timeline lists board, switch and coil");
    QTreeWidgetItem* fired = journal->topLevelItem(2);
    expect(fired->text(5).contains(QLatin1String("seq 4")), "the coil names the switch as its cause");
    Q_EMIT journal->itemClicked(fired, 0);
    settle();
    expect(vm->selected() == coil && vm->selectedEvent() == 5,
           "choosing the event in the timeline chooses its component in every view");
    auto* details = vm->findChild<QLabel*>(QStringLiteral("details"));
    expect(details && details->text().contains(QLatin1String("seq 4")), "and says what caused it");
    vm->tabs()->setCurrentIndex(0);
    vm->grab();
    vm->tabs()->setCurrentIndex(1);
    vm->grab();
    vm->tabs()->setCurrentIndex(2);
    vm->grab();

    // The wiring lives as the playfield does: the switch and the coil it fired lit, an LED of a
    // string in its own colour, the string's data line with it, and what changed flashing.
    std::string led;
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Led)) {
        if (model::intField(device->fields, "ledNumber", -1) == 0) {
            led = device->id;
        }
    }
    const model::Component* ledComponent = window.game()->find(led);
    const std::string string
        = ledComponent ? model::textField(ledComponent->fields, "string") : std::string();
    expect(vm->wiringShows(led), "the wiring draws the LED in its string's chain");
    expect(vm->wiringShows(string), "and the string on its board's pin");
    expect(vm->wiringLight(button) == QColor(0x25, 0x63, 0xeb)
               && vm->wiringLight(coil) == QColor(0xe8, 0x59, 0x0c),
           "the closed switch and the fired coil are lit in the wiring");
    expect(!vm->wiringLight(led).isValid() && !vm->wiringLight(string).isValid(),
           "the LED and its string are dark");
    vm->session()->feed(
        R"({"seq":6,"t":1.5,"board":2,"ev":"leds","pin":29,"count":3,"pixels":{"0":"402000"}})");
    expect(vm->wiringLight(led) == QColor(0x40, 0x20, 0x00),
           "the lit LED shows its colour and brightness in the wiring");
    expect(vm->wiringLight(string).isValid(), "its string's data line is live");
    expect(vm->wiringFlash(led) > 0.5, "the LED that just changed flashes");
    QElapsedTimer faded;
    faded.start();
    while (faded.elapsed() < 800) {
        QApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    expect(vm->wiringFlash(led) == 0 && vm->wiringLight(led).isValid(),
           "the flash fades, the LED stays lit");
    vm->session()->feed(R"({"seq":7,"t":1.6,"ev":"host","connected":true})");
    settle();
    expect(journal->topLevelItem(journal->topLevelItemCount() - 1)
               ->text(4)
               .contains(QLatin1String("ppuc-pinmame on the bus")),
        "a game's host is ppuc-pinmame");

    // What the run finds goes to the Issues list.
    vm->session()->feed(R"({"seq":8,"t":2.0,"board":2,"ev":"finding","kind":"switchNotWired","number":77})");
    settle();
    bool listed = false;
    for (int i = 0; i < window.issueList()->count(); ++i) {
        listed = listed || window.issueList()->item(i)->text().contains(QLatin1String("switch 77"));
    }
    expect(listed, "a switch no board serves is in the Issues list");

    // ppuc-bus could not configure the boards: a finding, not only a line of the log.
    vm->hostSaid(QStringLiteral("PPUC: soft restart startup failed; startup aborted."));
    settle();
    auto* findings = vm->findChild<QListWidget*>(QStringLiteral("findings"));
    bool failed = false;
    for (int i = 0; findings && i < findings->count(); ++i) {
        failed = failed || findings->item(i)->text().contains(QLatin1String("could not configure"));
    }
    expect(failed, "a configuration ppuc-bus could not finish is a finding");
    vm->close();
}

// The Virtual Machine with the real programs: ppuc-io-sim and a ppuc-pinmame whose libppuc has
// the simulator transport, on a project named by PPUC_CONFIG_VM_PROJECT (with PPUC_CONFIG_VM_PPUC
// and PPUC_CONFIG_VM_SIM for the two programs). Skipped without them.
// The timeline as a logic analyser shows it: a track for every switch, output and LED, the whole
// run kept, zoomed by the wheel around the mouse and scrolled by dragging, following the run
// until scrolled back.
void testVirtualMachineTimeline()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    window.showVirtualMachine();
    settle();
    auto* vm = window.findChild<app::VirtualMachineWindow*>(QStringLiteral("virtualMachine"));
    expect(vm != nullptr, "the virtual machine");
    vm->tabs()->setCurrentIndex(2);
    vm->resize(1400, 900);
    settle();
    std::string button;
    std::string coil;
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Switch)) {
        if (model::intField(device->fields, "number") == 112) {
            button = device->id;
        }
    }
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Output)) {
        if (model::intField(device->fields, "number") == 45) {
            coil = device->id;
        }
    }
    std::string led;
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Led)) {
        if (model::intField(device->fields, "ledNumber", -1) == 0) {
            led = device->id;
        }
    }
    expect(!button.empty() && !coil.empty() && !led.empty(), "a switch, a coil and an LED");
    auto track = [&](const std::string& id) -> std::optional<app::VirtualMachineWindow::TimelineTrack> {
        for (const auto& t : vm->timelineView().tracks) {
            if (t.componentId == id) {
                return t;
            }
        }
        return std::nullopt;
    };
    expect(track(button) && track(coil) && track(led),
           "the switch, the coil and the LED have tracks before the run");

    std::vector<std::string> lines = {
        R"({"seq":1,"t":0.01,"board":2,"ev":"board","address":2,"type":"IO_16_8_1","fw":"0.4.0","pio":"fifo","diodes":true})",
        R"({"seq":2,"t":0.02,"board":2,"ev":"boardState","type":"IO_16_8_1","state":"running","lastStart":"power-on"})",
        R"({"seq":3,"t":0.5,"board":2,"ev":"wiring","switches":[112,111],"outputs":[{"pin":19,"number":45,"role":"coil","power":255,"minPulseTime":0,"maxPulseTime":40,"holdPower":0,"fastSwitch":112}],"lamps":[]})",
        R"({"seq":4,"t":1.0,"board":2,"ev":"switch","number":112,"closed":true,"pin":3})",
        R"({"seq":5,"t":1.0003,"board":2,"ev":"pin","pin":19,"value":255,"range":255,"role":"coil","number":45})",
        R"({"seq":6,"t":1.0103,"board":2,"ev":"pin","pin":19,"value":90,"range":255,"role":"coil","number":45})",
        R"({"seq":7,"t":1.0403,"board":2,"ev":"pin","pin":19,"value":0,"range":255,"role":"coil","number":45})",
        R"({"seq":8,"t":1.2,"board":2,"ev":"switch","number":112,"closed":false,"pin":3})",
    };
    // An LED blinking through the run, faster than a pixel at the widest zoom.
    for (int i = 0; i < 400; ++i) {
        lines.push_back(R"({"seq":)" + std::to_string(9 + i) + R"(,"t":)" + std::to_string(1.5 + i * 0.01)
                        + R"(,"board":2,"ev":"leds","pin":29,"count":3,"pixels":{"0":")"
                        + (i % 2 ? "000000" : "ff8000") + R"("}})");
    }
    for (const std::string& line : lines) {
        vm->session()->feed(line.c_str());
    }
    settle();
    expect(vm->state().now() > 5.4, "five and a half seconds of run");
    QWidget* canvas = vm->timelineCanvas();
    expect(canvas && canvas->width() > 600, "the timeline is shown");
    app::VirtualMachineWindow::TimelineView view = vm->timelineView();
    const double right = view.begin + (canvas->width() - view.namesWidth - 4) * view.secondsPerPixel;
    expect(view.following && right >= vm->state().now(), "following: the present is in view");
    bool header = false;
    for (const auto& t : view.tracks) {
        header = header || (t.header && t.label.startsWith(QLatin1String("Board 2")));
    }
    expect(header, "the tracks grouped under their board");
    vm->grab();

    auto wheel = [&](double x, QPoint angle, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        const QPointF at(x, canvas->height() / 2.0);
        QWheelEvent event(at, canvas->mapToGlobal(at), QPoint(), angle, Qt::NoButton, modifiers,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas, &event);
    };
    auto key = [&](int code) {
        QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier);
        QApplication::sendEvent(canvas, &press);
    };
    auto timeAt = [&](double x) {
        const auto v = vm->timelineView();
        return v.begin + (x - v.namesWidth) * v.secondsPerPixel;
    };

    // Zoomed in while following, the present stays at the right edge.
    wheel(700, QPoint(0, 120));
    wheel(700, QPoint(0, 120));
    view = vm->timelineView();
    expect(view.following
               && view.begin + (canvas->width() - view.namesWidth - 4) * view.secondsPerPixel
                      >= vm->state().now(),
           "zoomed in, still following");
    // Scrolled back, it stays; zoomed around the mouse, the time under it stays.
    wheel(800, QPoint(0, 120), Qt::ShiftModifier);
    wheel(800, QPoint(0, 120), Qt::ShiftModifier);
    expect(!vm->timelineView().following, "scrolled back: no longer following");
    const double before = vm->timelineView().secondsPerPixel;
    const double under = timeAt(700);
    for (int i = 0; i < 20; ++i) {
        wheel(700, QPoint(0, 120));
    }
    view = vm->timelineView();
    expect(view.secondsPerPixel < before / 500, "the wheel zooms in");
    expect(std::abs(timeAt(700) - under) < 4 * before, "around the mouse");
    vm->grab();

    // To a microsecond, no closer.
    for (int i = 0; i < 40; ++i) {
        wheel(700, QPoint(0, 120));
    }
    expect(vm->timelineView().secondsPerPixel >= 1e-7 && vm->timelineView().secondsPerPixel < 2e-7,
           "a microsecond is ten pixels at the closest");
    vm->grab();

    // Home: the whole run; End: following again.
    key(Qt::Key_Home);
    view = vm->timelineView();
    expect(view.begin == 0 && view.secondsPerPixel * (canvas->width() - view.namesWidth) > 5.4,
           "Home shows the whole run");
    vm->grab();
    wheel(800, QPoint(0, 120));
    wheel(800, QPoint(0, 120), Qt::ShiftModifier);
    key(Qt::Key_End);
    expect(vm->timelineView().following, "End follows the run again");

    // A click on a track chooses its component; a click on its edge the event there.
    auto click = [&](QPointF at) {
        QMouseEvent press(QEvent::MouseButtonPress, at, canvas->mapToGlobal(at), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, at, canvas->mapToGlobal(at), Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(canvas, &release);
        settle();
    };
    click(QPointF(40, track(coil)->y));
    expect(vm->selected() == coil, "the coil's name chooses the coil");
    key(Qt::Key_Home);
    view = vm->timelineView();
    click(QPointF(view.namesWidth + (1.0003 - view.begin) / view.secondsPerPixel, track(coil)->y));
    expect(vm->selected() == coil && vm->selectedEvent() == 5, "its edge the coil firing");

    // A board folds away and opens again.
    const std::size_t all = vm->timelineView().tracks.size();
    std::optional<app::VirtualMachineWindow::TimelineTrack> board;
    for (const auto& t : vm->timelineView().tracks) {
        if (t.header && t.label.startsWith(QLatin1String("Board 2"))) {
            board = t;
        }
    }
    click(QPointF(40, board->y));
    expect(vm->timelineView().tracks.size() < all && !track(coil), "a click on the board folds it");
    vm->grab();
    // Shorter, the list may have scrolled: the board's header where it is now.
    for (const auto& t : vm->timelineView().tracks) {
        if (t.header && t.label.startsWith(QLatin1String("Board 2"))) {
            board = t;
        }
    }
    click(QPointF(40, board->y));
    expect(vm->timelineView().tracks.size() == all, "and opens it");

    // Every switch, every lamp, every coil at once, in all boards.
    auto* lamps = vm->findChild<QCheckBox*>(QStringLiteral("showLights"));
    auto* switches = vm->findChild<QCheckBox*>(QStringLiteral("showSwitches"));
    auto* coils = vm->findChild<QCheckBox*>(QStringLiteral("showCoils"));
    expect(lamps && switches && coils, "the toolbar shows and hides kinds of tracks");
    lamps->setChecked(false);
    settle();
    expect(!track(led) && track(coil) && track(button), "the lamps hidden, the rest there");
    switches->setChecked(false);
    coils->setChecked(false);
    settle();
    expect(!track(led) && !track(coil) && !track(button), "and all of them");
    vm->grab();
    lamps->setChecked(true);
    switches->setChecked(true);
    coils->setChecked(true);
    settle();
    expect(vm->timelineView().tracks.size() == all, "shown again");

    // The trace keeps the LED's every change and its colour.
    const sim::ChannelKey ledKey{sim::ChannelKey::Kind::Led, 2, 29, 0, -1};
    expect(vm->state().channel(ledKey) && vm->state().channel(ledKey)->samples.size() == 400,
           "the LED's every change is kept");
}

// A run writes its log: what the simulator and ppuc-pinmame wrote, and the events.
void testSimulatorSessionLog()
{
#ifndef Q_OS_WIN
    QTemporaryDir folder;
    const QString game = folder.filePath(QStringLiteral("game"));
    QDir().mkpath(game);
    QFile config(game + QStringLiteral("/io-boards.yaml"));
    expect(config.open(QIODevice::WriteOnly) && config.write("boards: []\n") > 0, "a game folder");
    config.close();
    // A stand-in for ppuc-io-sim that only writes.
    const QString fake = folder.filePath(QStringLiteral("fake-sim.sh"));
    QFile script(fake);
    expect(script.open(QIODevice::WriteOnly)
               && script.write("#!/bin/sh\necho 'READY fake simulator'\nsleep 3\n") > 0,
           "a fake simulator");
    script.close();
    script.setPermissions(script.permissions() | QFileDevice::ExeOwner);
    app::SimulatorSession session;
    const QString logs = folder.filePath(QStringLiteral("logs/run-1"));
    session.setLogFolder(logs);
    QString error;
    expect(session.start(fake, game, QString(), {}, &error), "started: " + error.toStdString());
    QElapsedTimer timer;
    timer.start();
    auto read = [](const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    };
    while (!read(logs + QStringLiteral("/ppuc-io-sim.log")).contains(QLatin1String("READY"))
           && timer.elapsed() < 3000) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    session.stop();
    expect(read(logs + QStringLiteral("/ppuc-io-sim.log")).contains(QLatin1String("READY fake simulator")),
           "the simulator's output in its log");
    // Started without ppuc-pinmame, the boards alone: the host on the bus is ppuc-bus (the bench).
    expect(QFileInfo::exists(logs + QStringLiteral("/ppuc-bus.log"))
               && !QFileInfo::exists(logs + QStringLiteral("/ppuc-pinmame.log"))
               && QFileInfo::exists(logs + QStringLiteral("/events.jsonl.gz")),
           "beside ppuc-bus's and the events'");
    expect(app::VirtualMachineWindow::logsFolder().endsWith(QLatin1String("logs/virtual-machine")),
           "runs log under the application's data");
#endif
}

// Choosing a variant shows its machine: its own playfield over the machine's, its devices, its
// wiring. Without a run; a run keeps its variant until it is stopped.
// Back in time and on the bus: a click on the ruler shows the machine at that time in the
// playfield and the wiring, a drag chooses a window whose bus activity is summed up, and the
// frames on the wire are lanes, one for each sender, a click on a frame telling what it is.
void testVirtualMachineTimeTravel()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "the window opens the minimal game");
    settle();
    window.showVirtualMachine();
    settle();
    auto* vm = window.findChild<app::VirtualMachineWindow*>(QStringLiteral("virtualMachine"));
    expect(vm != nullptr, "the virtual machine");
    vm->tabs()->setCurrentIndex(2);
    // Tall enough for every track above the bottom tabs.
    vm->resize(1400, 1300);
    settle();
    std::string button;
    std::string coil;
    std::string led;
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Switch)) {
        button = model::intField(device->fields, "number") == 112 ? device->id : button;
    }
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Output)) {
        coil = model::intField(device->fields, "number") == 45 ? device->id : coil;
    }
    for (const model::Component* device : window.game()->ofKind(ComponentKind::Led)) {
        led = model::intField(device->fields, "ledNumber", -1) == 0 ? device->id : led;
    }
    const char* const lines[] = {
        R"({"seq":1,"t":0.01,"board":2,"ev":"board","address":2,"type":"IO_16_8_1","fw":"0.4.0","pio":"fifo","diodes":true})",
        R"({"seq":2,"t":0.02,"board":2,"ev":"boardState","type":"IO_16_8_1","state":"running","lastStart":"power-on"})",
        R"({"seq":3,"t":1.0,"board":2,"ev":"switch","number":112,"closed":true,"pin":3})",
        R"({"seq":4,"t":1.0003,"board":2,"ev":"pin","pin":19,"value":255,"range":255,"role":"coil","number":45})",
        R"({"seq":5,"t":1.0403,"board":2,"ev":"pin","pin":19,"value":0,"range":255,"role":"coil","number":45})",
        R"({"seq":6,"t":1.2,"board":2,"ev":"switch","number":112,"closed":false,"pin":3})",
        R"({"seq":7,"t":1.5,"board":2,"ev":"leds","pin":29,"count":3,"pixels":{"0":"00ff00"}})",
        R"({"seq":8,"t":2.0,"board":2,"ev":"leds","pin":29,"count":3,"pixels":{"0":"000000"}})",
        R"({"seq":9,"t":1.0006,"ev":"frame","start":1.000000,"us":520,"len":13,"type":"output","crc":true,"collision":false,"next":2,"fseq":7,"epoch":1,"flags":0,"info":"coils 0; lamps -; GI 8/8/8/8/8","hex":"a50102070100000000000000ff"})",
        R"({"seq":10,"t":1.0012,"board":2,"ev":"frame","start":1.000620,"us":440,"len":11,"type":"switches","crc":true,"collision":false,"next":-1,"fseq":3,"epoch":1,"flags":0,"info":"closed 0; status 00","hex":"a502ff030101000001aabb"})",
        R"({"seq":11,"t":1.0046,"ev":"frame","start":1.004000,"us":520,"len":13,"type":"collision","crc":false,"collision":true,"hex":"ff5a5a5a5a5a5a5a5a5a5a5a5a"})",
        R"({"seq":12,"t":2.5,"ev":"bus","outputFramesPerSec":250,"wireLoad":0.3,"chainUs":900,"collisions":1})",
    };
    for (const char* line : lines) {
        vm->session()->feed(line);
    }
    settle();
    auto* time = vm->findChild<QLabel*>(QStringLiteral("viewTime"));
    auto* live = vm->findChild<QPushButton*>(QStringLiteral("backToLive"));
    expect(time && time->text() == QLatin1String("Live") && live && !live->isEnabled(),
           "the views show the machine now");
    expect(!vm->active(button) && !vm->active(coil) && vm->ledColour(led).empty(),
           "now: the switch open, the coil off, the LED dark");

    // A click on the ruler at 1.02 s: the switch closed and the coil on, in every view.
    auto* canvas = vm->timelineCanvas();
    vm->timelineCanvas()->setFocus();
    QKeyEvent home(QEvent::KeyPress, Qt::Key_Home, Qt::NoModifier);
    QApplication::sendEvent(canvas, &home);
    settle();
    const app::VirtualMachineWindow::TimelineView view = vm->timelineView();
    auto xOf = [&](double t) {
        return view.namesWidth + (t - view.begin) / view.secondsPerPixel;
    };
    auto mouse = [&](QEvent::Type type, QPointF at, Qt::MouseButtons buttons) {
        QMouseEvent event(type, at, canvas->mapToGlobal(at), Qt::LeftButton, buttons,
                          Qt::NoModifier);
        QApplication::sendEvent(canvas, &event);
    };
    const QPointF onRuler(xOf(1.02), 10);
    mouse(QEvent::MouseButtonPress, onRuler, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, onRuler, Qt::NoButton);
    settle();
    expect(vm->timeCursor() && std::abs(*vm->timeCursor() - 1.02) < 3 * view.secondsPerPixel,
           "a click on the ruler takes the views to that time");
    expect(vm->active(button) && vm->active(coil), "then: the switch closed and the coil on");
    expect(vm->wiringLight(coil).isValid(), "the wiring shows the coil on then");
    expect(time->text().contains(QLatin1String("At 1.0")) && live->isEnabled(),
           "the window says which time it shows");
    auto* details = vm->findChild<QLabel*>(QStringLiteral("details"));
    vm->select(coil);
    settle();
    expect(details->text().contains(QLatin1String("On at 1.0")), "the details say on at that time");
    vm->setTimeCursor(1.7);
    settle();
    expect(vm->ledColour(led) == "00ff00" && !vm->active(coil),
           "at 1.7 s the LED is green and the coil off");
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(canvas, &escape);
    settle();
    expect(!vm->timeCursor() && vm->ledColour(led).empty(), "Esc: live again");

    // The bus: a lane for the host and one for board 2, the frames on them.
    bool busHeader = false;
    int hostLane = -1;
    int boardLane = -1;
    for (const auto& track : vm->timelineView().tracks) {
        busHeader = busHeader || (track.header && track.label.startsWith(QLatin1String("Bus")));
        hostLane = track.label.startsWith(QLatin1String("Host")) ? track.y : hostLane;
        boardLane = !track.header && track.label == QLatin1String("Board 2") ? track.y : boardLane;
    }
    expect(busHeader && hostLane >= 0 && boardLane >= 0, "the bus has a lane for each sender");
    // Close enough to see one frame: the host's output frame at 1.000 s.
    vm->timelineCanvas()->setFocus();
    QKeyEvent left(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
    QApplication::sendEvent(canvas, &left);
    for (int i = 0; i < 40 && vm->timelineView().secondsPerPixel > 2e-5; ++i) {
        const app::VirtualMachineWindow::TimelineView now = vm->timelineView();
        const QPointF at(now.namesWidth + (1.0003 - now.begin) / now.secondsPerPixel, 100);
        QWheelEvent wheel(at, canvas->mapToGlobal(at), QPoint(), QPoint(0, 240), Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas, &wheel);
    }
    settle();
    const app::VirtualMachineWindow::TimelineView close = vm->timelineView();
    const double frameX = close.namesWidth + (1.00026 - close.begin) / close.secondsPerPixel;
    int hostY = -1;
    for (const auto& track : close.tracks) {
        hostY = track.label.startsWith(QLatin1String("Host")) ? track.y : hostY;
    }
    const QPointF onFrame(frameX, hostY);
    mouse(QEvent::MouseButtonPress, onFrame, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, onFrame, Qt::NoButton);
    settle();
    expect(vm->selectedFrame() && vm->selectedFrame()->type == "output",
           "a click on a frame chooses it");
    expect(details->text().contains(QLatin1String("Frame: output"))
               && details->text().contains(QLatin1String("a5 01 02 07"))
               && details->text().contains(QLatin1String("Coils on")),
           "the details decode it, with its bytes");

    // A window of time: its bus activity.
    QKeyEvent homeAgain(QEvent::KeyPress, Qt::Key_Home, Qt::NoModifier);
    QApplication::sendEvent(canvas, &homeAgain);
    settle();
    const app::VirtualMachineWindow::TimelineView whole = vm->timelineView();
    auto wholeX = [&](double t) {
        return whole.namesWidth + (t - whole.begin) / whole.secondsPerPixel;
    };
    mouse(QEvent::MouseButtonPress, QPointF(wholeX(0.9), 10), Qt::LeftButton);
    mouse(QEvent::MouseMove, QPointF(wholeX(1.05), 10), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, QPointF(wholeX(1.05), 10), Qt::NoButton);
    settle();
    expect(vm->timeWindow() && !vm->timeCursor(), "a drag on the ruler chooses a window");
    const sim::BusSummary bus = vm->busSummary();
    expect(bus.frames == 3 && bus.collisions == 1 && bus.chains == 1
               && std::abs(bus.chainMaxUs - 540) < 1,
           "the window's bus: three frames, a collision, the chain time");
    auto* summary = vm->findChild<QLabel*>(QStringLiteral("busSummary"));
    auto* frames = vm->findChild<QTreeWidget*>(QStringLiteral("busFrames"));
    expect(summary && summary->text().contains(QLatin1String("3 frames")),
           "the headline says how much");
    auto* figures = vm->findChild<QTreeWidget*>(QStringLiteral("busFigures"));
    QTreeWidgetItem* collisions = figures ? figures->topLevelItem(0) : nullptr;
    expect(collisions && collisions->text(0) == QLatin1String("Collisions")
               && collisions->text(1) == QLatin1String("1")
               && collisions->foreground(1).color() == QColor(0xc0, 0x26, 0x26),
           "the figures are rows, what went wrong in red");
    auto* kinds = vm->findChild<QTreeWidget*>(QStringLiteral("busKinds"));
    expect(kinds && kinds->topLevelItemCount() == 3, "frames by sender and type in a table");
    expect(frames && frames->topLevelItemCount() == 3
               && frames->topLevelItem(2)->text(5) == QLatin1String("collision"),
           "and lists the frames");
    expect(frames->topLevelItem(1)->text(6).startsWith(QLatin1String("Closed:"))
               && frames->topLevelItem(1)->toolTip(6).contains(QLatin1String("Status:")),
           "in words, the whole of it in the tooltip");
    Q_EMIT frames->itemClicked(frames->topLevelItem(0), 0);
    settle();
    expect(details->text().contains(QLatin1String("Coils on"))
               && details->text().indexOf(QLatin1String("Coils on"))
                   < details->text().indexOf(QLatin1String("Sender"))
               && details->text().indexOf(QLatin1String("Sender"))
                   < details->text().indexOf(QLatin1String("a5 01 02 07")),
           "a frame chosen in the list is decoded on the right: its words, its fields, its "
           "bytes last");
    // The window's edges move with the mouse, the band on the ruler moves it whole, Shift snaps
    // to frame starts, and the edges can be typed.
    auto drag = [&](double from, double to, double y, Qt::KeyboardModifiers modifiers) {
        auto send = [&](QEvent::Type type, double x, Qt::MouseButtons buttons) {
            const QPointF at(x, y);
            QMouseEvent event(type, at, canvas->mapToGlobal(at), Qt::LeftButton, buttons,
                              modifiers);
            QApplication::sendEvent(canvas, &event);
        };
        send(QEvent::MouseButtonPress, from, Qt::LeftButton);
        send(QEvent::MouseMove, (from + to) / 2, Qt::LeftButton);
        send(QEvent::MouseMove, to, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, to, Qt::NoButton);
        settle();
    };
    const double px = whole.secondsPerPixel;
    const auto chosen = *vm->timeWindow();
    drag(wholeX(chosen.second), wholeX(1.3), 10, Qt::NoModifier);
    expect(std::abs(vm->timeWindow()->first - chosen.first) < 1e-9
               && std::abs(vm->timeWindow()->second - 1.3) < 2 * px,
           "the window's right edge is dragged");
    drag(wholeX(chosen.first), wholeX(0.5), 200, Qt::NoModifier);
    expect(std::abs(vm->timeWindow()->first - 0.5) < 2 * px
               && std::abs(vm->timeWindow()->second - 1.3) < 2 * px,
           "its left edge too, from the tracks as well");
    const auto before = *vm->timeWindow();
    drag(wholeX(0.9), wholeX(1.0), 10, Qt::NoModifier);
    expect(std::abs(vm->timeWindow()->first - (before.first + 0.1)) < 2 * px
               && std::abs(vm->timeWindow()->second - (before.second + 0.1)) < 2 * px,
           "the band on the ruler moves it whole");
    drag(wholeX(vm->timeWindow()->first), wholeX(1.0002), 10, Qt::ShiftModifier);
    const double snapped = vm->timeWindow()->first;
    expect(std::abs(snapped - 1.0) < 1e-9 || std::abs(snapped - 1.00062) < 1e-9
               || std::abs(snapped - 1.004) < 1e-9,
           "Shift snaps an edge to a frame's start");
    const auto kept = *vm->timeWindow();
    mouse(QEvent::MouseButtonPress, QPointF(wholeX(1.1), 10), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, QPointF(wholeX(1.1), 10), Qt::NoButton);
    settle();
    expect(vm->timeCursor() && *vm->timeWindow() == kept,
           "a click in the band still takes the views to that time");
    vm->setTimeCursor(std::nullopt);
    auto* to = vm->findChild<QDoubleSpinBox*>(QStringLiteral("busWindowTo"));
    expect(to && std::abs(to->value() - kept.second) < 1e-6, "the edges as numbers");
    to->setValue(1.0045);
    settle();
    expect(std::abs(vm->timeWindow()->second - 1.0045) < 1e-9, "typed, they move the window");

    auto* showBus = vm->findChild<QCheckBox*>(QStringLiteral("showBus"));
    expect(showBus && showBus->isChecked(), "the bus is shown");
    showBus->setChecked(false);
    settle();
    bool anyLane = false;
    for (const auto& track : vm->timelineView().tracks) {
        anyLane = anyLane || track.label.startsWith(QLatin1String("Host"));
    }
    expect(!anyLane && !vm->session()->framesShown(), "hidden, and the frames no longer asked for");
    showBus->setChecked(true);
    vm->findChild<QTabWidget*>(QStringLiteral("timelineBottom"))->setCurrentIndex(1);
    vm->setTimeWindow(std::make_pair(0.9, 1.05));
    Q_EMIT frames->itemClicked(frames->topLevelItem(1), 0);
    settle();
    vm->grab().save(QDir::temp().filePath(QStringLiteral("virtual-machine-bus.png")));
    vm->close();
}

// The timeline's folds and the kinds it hides are the user's: a variant switch keeps them, and
// the next window on the same project opens them as they were left.
void testVirtualMachineTimelineFolds()
{
    model::Game game;
    game.setProjectId("timeline-folds-test");
    game.game().fields.set("title", Value::string("Machine"));
    for (const char* title : { "ROM", "Other ROM" }) {
        Value fields = Value::map();
        fields.set("title", Value::string(title));
        game.add(ComponentKind::Variant, fields);
    }
    Value boardFields = Value::map();
    boardFields.set("number", Value::integer(1));
    const std::string board = game.add(ComponentKind::Board, boardFields).id;
    Value switchFields = Value::map();
    switchFields.set("board", Value::string(board));
    switchFields.set("number", Value::integer(13));
    switchFields.set("port", Value::integer(3));
    game.add(ComponentKind::Switch, switchFields);
    QSettings().remove(QStringLiteral("virtualMachine/timeline-folds-test"));
    auto exporter = [](const std::string&, QString* error) -> std::optional<QString> {
        *error = QStringLiteral("not exported in this test");
        return std::nullopt;
    };
    const char* const boards[] = {
        R"({"seq":1,"t":0.01,"board":1,"ev":"boardState","type":"IO_16_8_1","state":"running","lastStart":"power-on"})",
        R"({"seq":2,"t":0.02,"board":2,"ev":"boardState","type":"Opto_16","state":"running","lastStart":"power-on"})",
    };
    auto open = [&](app::VirtualMachineWindow& vm) {
        vm.resize(1400, 900);
        vm.show();
        vm.tabs()->setCurrentIndex(2);
        for (const char* line : boards) {
            vm.session()->feed(line);
        }
        settle();
    };
    auto header = [](const app::VirtualMachineWindow& vm, const char* label) {
        for (const auto& track : vm.timelineView().tracks) {
            if (track.header && track.label.startsWith(QLatin1String(label))) {
                return track.y;
            }
        }
        return -1;
    };
    // The rows right under a group's header: a lane or a track when it is open.
    auto unfolded = [](const app::VirtualMachineWindow& vm, const char* label) {
        const auto tracks = vm.timelineView().tracks;
        for (std::size_t i = 0; i + 1 < tracks.size(); ++i) {
            if (tracks[i].header && tracks[i].label.startsWith(QLatin1String(label))) {
                return !tracks[i + 1].header;
            }
        }
        return false;
    };
    {
        app::VirtualMachineWindow vm([&game] { return &game; }, exporter);
        open(vm);
        expect(unfolded(vm, "Bus") && unfolded(vm, "Board 1"), "the groups start open");
        QWidget* canvas = vm.timelineCanvas();
        for (const char* label : { "Bus", "Board 1" }) {
            const QPointF at(100, header(vm, label));
            QMouseEvent press(QEvent::MouseButtonPress, at, canvas->mapToGlobal(at), Qt::LeftButton,
                              Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, at, canvas->mapToGlobal(at),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &release);
            settle();
        }
        expect(!unfolded(vm, "Bus") && !unfolded(vm, "Board 1"),
               "a click on a group's header folds it");
        auto* coils = vm.findChild<QCheckBox*>(QStringLiteral("showCoils"));
        coils->setChecked(false);
        settle();
        const double zoom = vm.timelineView().secondsPerPixel;
        vm.variantBox()->setCurrentIndex(1);
        settle();
        expect(!unfolded(vm, "Bus") && !unfolded(vm, "Board 1") && !coils->isChecked()
                   && vm.timelineView().secondsPerPixel == zoom,
               "another variant keeps the folds, the kinds hidden and the zoom");
        vm.close();
    }
    app::VirtualMachineWindow again(
        [&game] { return &game; }, exporter);
    open(again);
    expect(!unfolded(again, "Bus") && !unfolded(again, "Board 1"),
           "the next window on the project folds the same groups");
    auto* coils = again.findChild<QCheckBox*>(QStringLiteral("showCoils"));
    expect(coils && !coils->isChecked(), "and hides the same kinds");
    again.close();
    QSettings().remove(QStringLiteral("virtualMachine/timeline-folds-test"));
}

void testVirtualMachineVariants()
{
    auto pngOf = [](QColor colour) {
        QImage image(40, 80, QImage::Format_RGB32);
        image.fill(colour);
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        return std::make_shared<const std::string>(bytes.constData(), bytes.size());
    };
    model::Game game;
    game.game().fields.set("title", Value::string("Machine"));
    Value romFields = Value::map();
    romFields.set("title", Value::string("ROM"));
    const std::string rom = game.add(ComponentKind::Variant, romFields).id;
    Value luaFields = Value::map();
    luaFields.set("title", Value::string("Trinity"));
    const std::string lua = game.add(ComponentKind::Variant, luaFields).id;
    model::Asset machine;
    machine.path = runtime::kPlayfieldPicture;
    machine.bytes = pngOf(QColor(0xc0, 0, 0));
    game.assets().push_back(machine);
    model::Asset own;
    own.path = runtime::variantFilesPrefix(lua) + runtime::kPlayfieldPicture;
    own.bytes = pngOf(QColor(0, 0, 0xc0));
    game.assets().push_back(own);
    Value switchFields = Value::map();
    switchFields.set("number", Value::integer(13));
    switchFields.set("playfield", wizard::positionToValue({0.5, 0.9}));
    const std::string start = game.add(ComponentKind::Switch, switchFields).id;
    // A DIP switch of the Trinity variant only.
    Value dipFields = Value::map();
    dipFields.set("variant", Value::string(lua));
    const std::string dip = game.add(ComponentKind::DipSwitch, dipFields).id;

    app::VirtualMachineWindow vm([&game] { return &game; },
        [](const std::string&, QString* error) -> std::optional<QString> {
            *error = QStringLiteral("not exported in this test");
            return std::nullopt;
        });
    settle();
    auto* canvas = vm.findChild<app::PlayfieldCanvas*>(QStringLiteral("livePlayfield"));
    expect(canvas != nullptr, "the live playfield");
    auto shown = [&] {
        const QImage picture = canvas->picture().toImage();
        return picture.isNull() ? QColor() : picture.pixelColor(20, 40);
    };
    expect(vm.variantBox()->count() == 2, "both variants in the bench test");

    vm.setVariant(rom);
    settle();
    expect(vm.variant() == rom, "the ROM variant chosen");
    expect(shown() == QColor(0xc0, 0, 0), "a variant without a playfield shows the machine's");
    expect(vm.game() && !vm.game()->find(dip), "without the other variant's DIP switch");
    expect(canvas->dots().size() == 1 && canvas->dots().front().id == start, "the start button");

    vm.select(start);
    vm.variantBox()->setCurrentIndex(vm.variantBox()->findData(QString::fromStdString(lua)));
    settle();
    expect(vm.variant() == lua, "Trinity chosen in the box");
    expect(shown() == QColor(0, 0, 0xc0), "its own playfield, not the machine's");
    expect(vm.game()->find(dip) != nullptr, "its devices");
    expect(canvas->dots().size() == 1, "its markers on it");
    expect(vm.selected() == start, "the selection kept: the same device in both");

    vm.setVariant(rom);
    settle();
    expect(shown() == QColor(0xc0, 0, 0), "and back to the machine's");
}

void testVirtualMachineRun()
{
    const QString project = qEnvironmentVariable("PPUC_CONFIG_VM_PROJECT");
    const QString ppuc = qEnvironmentVariable("PPUC_CONFIG_VM_PPUC");
    const QString simulator = qEnvironmentVariable("PPUC_CONFIG_VM_SIM");
    if (project.isEmpty() || ppuc.isEmpty() || simulator.isEmpty()) {
        std::cout << "skipped: the virtual machine with the real programs (PPUC_CONFIG_VM_*)\n";
        return;
    }
    app::RunSettings settings = app::loadRunSettings();
    settings.ppucPinmame = ppuc;
    app::saveRunSettings(settings);
    QSettings().setValue(QString::fromLatin1(app::kBoardSimulatorKey), simulator);

    app::MainWindow window;
    expect(window.openPath(project), "the window opens the project");
    settle();
    window.showVirtualMachine();
    settle();
    auto* vm = window.findChild<app::VirtualMachineWindow*>(QStringLiteral("virtualMachine"));
    expect(vm != nullptr, "the virtual machine");
    // PPUC_CONFIG_VM_MODE: 0 a bench test (the default), 1 a Lua game, 2 the original ROM.
    vm->modeBox()->setCurrentIndex(qEnvironmentVariableIntValue("PPUC_CONFIG_VM_MODE"));
    auto* benchTest = vm->findChild<QComboBox*>(QStringLiteral("benchTest"));
    // PPUC_CONFIG_VM_BENCH: the bench on ppuc-bus (0 by hand, 1 the coil test, 2 the lamp test).
    benchTest->setCurrentIndex(qEnvironmentVariableIntValue("PPUC_CONFIG_VM_BENCH"));
    vm->start();
    expect(vm->running(), "the simulator runs");
    auto waitFor = [&](const std::function<bool()>& done, int ms) {
        QElapsedTimer timer;
        timer.start();
        while (!done() && timer.elapsed() < ms) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        return done();
    };
    if (!waitFor([&] { return vm->state().bus().host; }, 30000)) {
        if (auto* log = vm->findChild<QPlainTextEdit*>(QStringLiteral("log"))) {
            std::cout << log->toPlainText().toStdString() << '\n';
        }
        test::fail("ppuc-pinmame reaches the bus");
    }
    expect(waitFor([&] {
               int running = 0;
               for (const auto& [address, board] : vm->state().boards()) {
                   running += board.state == "running" && !board.switches.empty() ? 1 : 0;
               }
               return running > 0;
           }, 30000),
           "the boards are configured");
    // The game gets going (PPUC_CONFIG_VM_WARMUP_MS, 3 s by default), then a switch is pressed:
    // PPUC_CONFIG_VM_SWITCHES (comma separated), else the first three a board serves.
    // qEnvironmentVariableIntegerValue is Qt 6.10; the Linux CI has an older Qt.
    bool warmupSet = false;
    const int warmupMs = qEnvironmentVariableIntValue("PPUC_CONFIG_VM_WARMUP_MS", &warmupSet);
    waitFor([] { return false; }, warmupSet ? warmupMs : 3000);
    // PPUC_CONFIG_VM_PAUSE: a bench test paused for 3 s steps nothing, the host's output frames
    // change nothing; going on, it steps again.
    if (qEnvironmentVariableIsSet("PPUC_CONFIG_VM_PAUSE")) {
        const auto outputChanges = [&] {
            std::size_t changes = 0;
            std::string last;
            for (const sim::Frame& f : vm->state().frames()) {
                if (f.board < 0 && f.type == "output" && f.hex.size() > 14) {
                    // The payload: not the header's sequence, not the CRC.
                    const std::string payload = f.hex.substr(10, f.hex.size() - 14);
                    changes += payload != last ? 1 : 0;
                    last = payload;
                }
            }
            return changes;
        };
        vm->findChild<QPushButton*>(QStringLiteral("pause"))->click();
        waitFor([] { return false; }, 400);
        const std::size_t paused = outputChanges();
        waitFor([] { return false; }, 3000);
        std::cout << "paused: " << outputChanges() - paused << " output changes in 3 s\n";
        {
            const double from = vm->state().now() - 2.5;
            std::map<int, int> byPin;
            for (const auto& [key, channel] : vm->state().channels()) {
                if (key.kind == sim::ChannelKey::Kind::Led) {
                    for (const sim::Sample& sample : channel.samples) {
                        byPin[key.board * 100 + key.pin] += sample.t > from ? 1 : 0;
                    }
                }
            }
            for (const auto& [where, n] : byPin) {
                std::cout << "  LED changes while paused, board/pin " << where << ": " << n << "\n";
            }
        }
        expect(outputChanges() == paused, "paused, the bench test changes no output");
        vm->findChild<QPushButton*>(QStringLiteral("pause"))->click();
        waitFor([] { return false; }, 1500);
        expect(outputChanges() > paused, "going on, it steps again");
    }
    std::vector<int> numbers;
    for (const QString& n : qEnvironmentVariable("PPUC_CONFIG_VM_SWITCHES").split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        numbers.push_back(n.toInt());
    }
    for (const auto& [address, board] : vm->state().boards()) {
        for (int number : board.switches) {
            if (numbers.size() < 3 && qEnvironmentVariable("PPUC_CONFIG_VM_SWITCHES").isEmpty()) {
                numbers.push_back(number);
            }
        }
    }
    int pressed = 0;
    for (int number : numbers) {
        const std::vector<std::string> ids = vm->map()->switchComponents(number);
        if (!ids.empty()) {
            vm->press(ids.front(), false);
            ++pressed;
            waitFor([] { return false; }, 600);
        }
    }
    bool switchSeen = false;
    for (const sim::Event& e : vm->state().journal()) {
        switchSeen = switchSeen || e.kind == sim::Event::Kind::Switch;
    }
    expect(pressed > 0 && switchSeen, "pressed switches are in the journal");
    int linked = 0;
    int outputs = 0;
    for (const sim::Event& e : vm->state().journal()) {
        linked += e.cause != 0 && e.kind == sim::Event::Kind::Output ? 1 : 0;
        outputs += e.kind == sim::Event::Kind::Output && e.on ? 1 : 0;
    }
    std::cout << "virtual machine run: " << vm->state().journal().size() << " events, " << outputs
              << " outputs on, " << linked << " linked to a cause, "
              << vm->state().bus().framesPerSecond << " frames/s, " << vm->issues().size()
              << " issues\n";
    // PPUC_CONFIG_VM_SHOTS: a folder for a picture of each tab, as the run left it.
    if (const QString shots = qEnvironmentVariable("PPUC_CONFIG_VM_SHOTS"); !shots.isEmpty()) {
        vm->resize(1500, 950);
        for (int tab = 0; tab < vm->tabs()->count(); ++tab) {
            vm->tabs()->setCurrentIndex(tab);
            settle();
            vm->grab().save(shots + QStringLiteral("/virtual-machine-%1.png").arg(tab + 1));
        }
        // The timeline once more: the whole run, at its busiest track.
        std::size_t most = 0;
        std::string busiest;
        for (const auto& [key, channel] : vm->state().channels()) {
            const std::string id = vm->map()->componentOf(key);
            if (!id.empty() && channel.samples.size() > most) {
                most = channel.samples.size();
                busiest = id;
            }
        }
        vm->tabs()->setCurrentIndex(2);
        QKeyEvent home(QEvent::KeyPress, Qt::Key_Home, Qt::NoModifier);
        QApplication::sendEvent(vm->timelineCanvas(), &home);
        vm->select(busiest);
        settle();
        vm->grab().save(shots + QStringLiteral("/virtual-machine-4.png"));
    }
    if (qEnvironmentVariableIsSet("PPUC_CONFIG_VM_VERBOSE")) {
        // A few frames of each type in words.
        std::map<std::string, int> told;
        const std::deque<sim::Frame>& frames = vm->state().frames();
        for (std::size_t i = 0; i < frames.size(); ++i) {
            const bool device = frames[i].type == "config"
                && (frames[i].hex.substr(12, 2) == "70" || frames[i].hex.substr(12, 2) == "73"
                    || frames[i].hex.substr(12, 2) == "67");
            if (told[frames[i].type]++ < 4
                || (device && told[frames[i].hex.substr(12, 4)]++ < 3)) {
                std::cout << "  frame " << frames[i].type << ": "
                          << vm->frameText(i).summary << "\n";
            }
        }
        int litLeds = 0;
        for (const model::Component* led : window.game()->ofKind(ComponentKind::Led)) {
            litLeds += vm->map()->isActive(vm->state(), led->id) ? 1 : 0;
        }
        for (const auto& [address, board] : vm->state().boards()) {
            for (const auto& [pin, strip] : board.leds) {
                int on = 0;
                for (const auto& [index, colour] : strip) {
                    on += colour.find_first_not_of('0') != std::string::npos ? 1 : 0;
                }
                std::cout << "  board " << address << " string on GPIO " << pin << ": "
                          << strip.size() << " pixels, " << on << " lit\n";
            }
        }
        std::cout << "  LEDs lit in the project: " << litLeds << '\n';
        // The trace: what changed during the run, by kind of signal.
        std::map<int, std::pair<int, std::size_t>> traced;
        for (const auto& [key, channel] : vm->state().channels()) {
            const bool lit = std::any_of(channel.samples.begin(), channel.samples.end(),
                                         [](const sim::Sample& sample) { return sample.value != 0; });
            auto& [channels, changes] = traced[static_cast<int>(key.kind)];
            channels += lit ? 1 : 0;
            changes += channel.samples.size();
        }
        for (const auto& [kind, counts] : traced) {
            std::cout << "  trace kind " << kind << ": " << counts.first << " channels on at some "
                      << "time, " << counts.second << " changes\n";
        }
        for (const sim::Event& e : vm->state().journal()) {
            std::cout << "  " << e.seq << " " << e.t << " board " << e.board << " kind "
                      << static_cast<int>(e.kind) << " number " << e.number << " on " << e.on
                      << " cause " << e.cause << ' ' << e.what << '\n';
        }
        for (const validate::Issue& issue : vm->issues()) {
            std::cout << "  issue: " << issue.message << '\n';
        }
        if (auto* log = vm->findChild<QPlainTextEdit*>(QStringLiteral("log"))) {
            std::cout << log->toPlainText().toStdString() << '\n';
        }
    }
    vm->stop();
    expect(!vm->running(), "stopped");
    vm->close();
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication application(argc, argv);
    app::keepNumbersInTheCLocale();
    // The tests' own settings, apart from the user's (the session of open projects).
    QApplication::setOrganizationName(QStringLiteral("PPUC Config Tool Tests"));
    QApplication::setOrganizationDomain(QStringLiteral("tests.ppuc.org"));
    QApplication::setApplicationName(QStringLiteral("PPUC Config Tool Tests"));
    // What a timeline was left with in an earlier run (folds, kinds hidden) is not this run's.
    QSettings().remove(QStringLiteral("virtualMachine"));
    QSettings().remove(QStringLiteral("editor/allSettings"));
    QSettings().remove(QStringLiteral("tree/partOrder"));
    testEditThroughTheForm();
    testAddMoveDelete();
    testSaveAndReopen();
    testSettingsPages();
    testRuleEditor();
    testOpenDownload();
    testTables();
    testMedia();
    testSlides();
    testWiring();
    testLampPlaces();
    testWiringDiagram();
    testVirtualMachine();
    testCollaboration();
    testRulesPlayfield();
    pictureRulesPlayfield();
    testVirtualMachineVariants();
    testVirtualMachineTimeline();
    testVirtualMachineTimeTravel();
    testVirtualMachineTimelineFolds();
    testSimulatorSessionLog();
    testVirtualMachineRun();
    testAgentFiles();
    testAddressSwitch();
    testEffectForm();
    testPlayfield();
    testPlayfieldBoards();
    testCpuLedStrings();
    testMixedLamps();
    testHandbook();
    testOldFeatures();
    testWizard();
    testHelloWorldTutorial();
    testGerman();
    testGermanCoreTexts();
    testClipboard();
    testNavigationAndSettings();
    testSeveralProjects();
    testMachineAndVariantPages();
    testAddVariantFrom();
    testHelpAndWires();
    testRunHelpers();
    testChangedOnDisk();
    testScoreboardPage();
    testBlocklyRules();
    testOverviewAndNewProject();
    testIssueLinks();
    testLibrary();
    testPackEditors();
    testMonitors();
    testLedEffectPreview();
    testLedTreeOrder();
    testBoardDeviceGroups();
    testWheelGuard();
    testSources();
    testPupConvertDialog();
    testPupConvertDialogDownload();
    testHandbooks();
    testKitAddons();
    testProjectFolderInTheWindow();
    testRuleSidebar();
    testLuaLanguageServer();
    testRuleEditorWithLanguageServer();
    testVpxTableImport();
    testGiImport();
    std::cout << "all widget tests passed\n";
    return 0;
}
