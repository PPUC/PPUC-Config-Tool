// The window, headless (QT_QPA_PLATFORM=offscreen): it opens a game, edits fields through the
// form, shows the issues, adds and deletes components, undoes, and saves what it edited.

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QListWidget>
#include <QSpinBox>
#include <QTreeWidget>

#include "ComponentEditor.h"
#include "MainWindow.h"
#include "TestSupport.h"
#include "model/Schema.h"
#include "project/ProjectFile.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;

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
    expect(root && root->childCount() == 4, "three boards and the rules under the game");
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
    expect(field<QComboBox>(window, "port")->currentText().startsWith("Out_1"),
           "the port shows the connector");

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

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication application(argc, argv);
    testEditThroughTheForm();
    testAddMoveDelete();
    testSaveAndReopen();
    std::cout << "all widget tests passed\n";
    return 0;
}
