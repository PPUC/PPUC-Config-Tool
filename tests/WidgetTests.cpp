// The window, headless (QT_QPA_PLATFORM=offscreen): it opens a game, shows its components, edits a
// field and saves what it edited.

#include <QApplication>
#include <QTableWidget>
#include <QTreeWidget>

#include "MainWindow.h"
#include "TestSupport.h"
#include "project/ProjectFile.h"

using namespace ppucconfig;
using test::expect;

namespace {

QTreeWidgetItem* findItem(QTreeWidgetItem* item, const QString& prefix)
{
    if (item->text(0).startsWith(prefix)) {
        return item;
    }
    for (int i = 0; i < item->childCount(); ++i) {
        if (QTreeWidgetItem* found = findItem(item->child(i), prefix)) {
            return found;
        }
    }
    return nullptr;
}

void testOpenEditSave()
{
    app::MainWindow window;
    const QString fixture =
        QString::fromStdString(test::fixture("minimal-game").string());
    expect(window.openPath(fixture), "the window opens the minimal game");
    QTreeWidgetItem* root = window.tree()->topLevelItem(0);
    expect(root && root->childCount() == 4, "three boards and the rules under the game");

    QTreeWidgetItem* flipper = findItem(root, QStringLiteral("Output 45"));
    expect(flipper && flipper->parent()->text(0).startsWith(QStringLiteral("Board 2")),
           "the flipper is under its board");
    window.tree()->setCurrentItem(flipper);
    QTableWidgetItem* maxPulse = nullptr;
    QTableWidgetItem* fastFlip = nullptr;
    for (int row = 0; row < window.fields()->rowCount(); ++row) {
        const QString key = window.fields()->item(row, 0)->text();
        if (key == QStringLiteral("maxPulseTime")) {
            maxPulse = window.fields()->item(row, 1);
        } else if (key == QStringLiteral("fastFlipSwitch")) {
            fastFlip = window.fields()->item(row, 1);
        }
    }
    expect(maxPulse && fastFlip, "the flipper's fields are shown");
    expect(fastFlip->text().startsWith(QStringLiteral("Switch 112")),
           "a reference shows the switch it names");
    expect(!(fastFlip->flags() & Qt::ItemIsEditable), "and is not edited as text");
    maxPulse->setText(QStringLiteral("35"));

    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-window.png").string()));

    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "edited.ppuc";
    expect(window.saveTo(file) && !window.isModified(), "the window saves");
    project::OpenResult opened = project::openProject(file);
    expect(opened.game.has_value(), "what it saved opens");
    bool found = false;
    for (const model::Component* output : opened.game->ofKind(model::ComponentKind::Output)) {
        if (model::intField(output->fields, "number") == 45) {
            found = model::intField(output->fields, "maxPulseTime") == 35 &&
                    !output->fields.find("maxPulseTime")->isString();
        }
    }
    expect(found, "the edit was saved, and maxPulseTime is still a number");
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication application(argc, argv);
    testOpenEditSave();
    std::cout << "all widget tests passed\n";
    return 0;
}
