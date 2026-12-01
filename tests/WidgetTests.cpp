// The window, headless (QT_QPA_PLATFORM=offscreen): it opens a game, edits fields through the
// form, shows the issues, adds and deletes components, undoes, and saves what it edited.

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QSpinBox>
#include <QTreeWidget>

#include "ComponentEditor.h"
#include "edit/History.h"
#include "MainWindow.h"
#include "TestSupport.h"
#include "model/Schema.h"
#include "project/ProjectFile.h"
#include "FakeGitHub.h"
#include "team/GitHub.h"
#include "team/Team.h"
#include "team/TeamController.h"
#include "team/TeamDialogs.h"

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
    expect(root && root->childCount() == 5,
           "the settings, three boards and the rules under the game");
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

void testSettingsPages()
{
    app::MainWindow window;
    expect(window.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "opens");
    settle();
    const std::string gameId = window.game()->game().id;

    // Tilt: the switches game.yaml names, as references; a value not set is ppuc's default.
    window.selectPage("tilt");
    settle();
    expect(window.editor()->shownId() == gameId && window.editor()->shownPage() == "tilt",
           "the tilt page is shown");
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
    expect(model::fieldAt(window.game()->game().fields, "gameYaml.tilt.warnings")->text() == "3",
           "a game.yaml value is set");

    // ppuc.ini: a flag from the file, and a value set and cleared again.
    window.selectPage("ini");
    settle();
    window.grab().save(QString::fromStdString(
        (std::filesystem::temp_directory_path() / "ppuc-config-ini.png").string()));
    auto* ballSearch = field<QComboBox>(window, "ini.Runtime.BallSearch");
    expect(ballSearch->currentText() == "false", "the fixture's BallSearch=false is shown");
    ballSearch->setCurrentIndex(ballSearch->findData(QStringLiteral("true")));
    expect(model::fieldAt(window.game()->game().fields, "ini.Runtime.BallSearch")->text() ==
               "true",
           "a flag is set");
    auto* volume = field<QLineEdit>(window, "ini.Audio.Volume");
    expect(volume->text().isEmpty() && volume->placeholderText().contains("100"),
           "a key the file does not set shows the reference's example");
    volume->setText(QStringLiteral("80"));
    Q_EMIT volume->textEdited(QStringLiteral("80"));
    expect(model::fieldAt(window.game()->game().fields, "ini.Audio.Volume")->text() == "80",
           "a value is set");
    volume->setText(QString());
    Q_EMIT volume->textEdited(QString());
    expect(model::fieldAt(window.game()->game().fields, "ini.Audio.Volume") == nullptr,
           "and an emptied one is not written");

    // Switch groups: a new group is written once it has switches.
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
    expect(model::fieldAt(window.game()->game().fields, "ioBoards.switchGroups") == nullptr,
           "a group without switches is not written");
    table->item(0, 0)->setText(QStringLiteral("lanes"));
    table->item(0, 1)->setText(QStringLiteral("13, 22"));
    const value::Value* lanes =
        model::fieldAt(window.game()->game().fields, "ioBoards.switchGroups.lanes.switches");
    expect(lanes && lanes->items().size() == 2, "the group with its switches is written");

    window.undo();
    window.undo();
    settle();
    expect(model::fieldAt(window.game()->game().fields, "ioBoards.switchGroups") == nullptr,
           "and undone");
}

void testTeamThroughAFolder()
{
    test::TemporaryFolder folder;
    const std::filesystem::path shared = folder.path() / "shared";
    std::filesystem::create_directories(shared);

    app::MainWindow alice;
    alice.team()->setInteractive(false);
    expect(alice.openPath(QString::fromStdString(test::fixture("minimal-game").string())),
           "Alice opens the game");
    expect(alice.saveTo(folder.path() / "alice.ppuc"), "Alice saves it");
    expect(alice.team()->startTeamInFolder(QString::fromStdString(shared.string()),
                                           QStringLiteral("alice"), {QStringLiteral("bob")}),
           "Alice starts a team in the shared folder");

    std::filesystem::copy_file(folder.path() / "alice.ppuc", folder.path() / "bob.ppuc");
    app::MainWindow bob;
    bob.team()->setInteractive(false);
    expect(bob.openPath(QString::fromStdString((folder.path() / "bob.ppuc").string())),
           "Bob opens the project file Alice gave him");
    team::joinTeam(*bob.mutableGame(), "bob");
    expect(bob.saveProject(), "and works in it as Bob");
    settle();

    const std::string knocker = idOf(*alice.game(), ComponentKind::Output, 7);
    alice.applyEdit(edit::setField(*alice.game(), knocker, "maxPulseTime", value::Value::integer(25)));
    expect(alice.team()->syncClaims(), "Alice's edit claims the knocker");

    expect(bob.team()->syncClaims(), "Bob reads the claims");
    bob.applyEdit(edit::setField(*bob.game(), knocker, "maxPulseTime", value::Value::integer(99)));
    expect(fieldOf(*bob.game(), knocker, "maxPulseTime") == 30,
           "Bob cannot change what Alice works on");

    expect(alice.team()->shareChanges(QStringLiteral("a shorter knocker")), "Alice shares");
    expect(bob.team()->syncClaims() && bob.team()->pendingCount() == 1,
           "Bob sees one package waiting");
    expect(bob.team()->mergeChanges() == 1, "Bob merges it");
    expect(fieldOf(*bob.game(), knocker, "maxPulseTime") == 25, "Bob has Alice's knocker");
    bob.applyEdit(edit::setField(*bob.game(), knocker, "maxPulseTime", value::Value::integer(28)));
    expect(fieldOf(*bob.game(), knocker, "maxPulseTime") == 28,
           "with her version merged, Bob may change it again");

    // Both change the flipper; Alice takes Bob's in the merge.
    const std::string flipper = idOf(*alice.game(), ComponentKind::Output, 45);
    alice.applyEdit(edit::setField(*alice.game(), flipper, "minPulseTime", value::Value::integer(5)));
    bob.applyEdit(edit::setField(*bob.game(), flipper, "minPulseTime", value::Value::integer(7)));
    expect(bob.team()->shareChanges(QStringLiteral("flipper and knocker")), "Bob shares");
    alice.team()->setAutomaticChoice(team::MergeChoice::Theirs);
    expect(alice.team()->mergeChanges() == 1, "Alice merges Bob's package");
    expect(fieldOf(*alice.game(), flipper, "minPulseTime") == 7 &&
               fieldOf(*alice.game(), knocker, "maxPulseTime") == 28,
           "Alice has Bob's flipper and knocker");
    expect(!alice.isModified(), "a merge is saved");

    const QString history = app::teamHistoryText(*alice.game());
    expect(history.contains(QStringLiteral("a shorter knocker")) &&
               history.contains(QStringLiteral("flipper and knocker")),
           "the history has both packages with their comments");
}

// Runs until a callback answered: the fake GitHub answers from the event loop.
template <typename Call>
void waitFor(Call call)
{
    bool done = false;
    call([&] { done = true; });
    for (int i = 0; i < 1000 && !done; ++i) {
        QApplication::processEvents();
    }
    expect(done, "GitHub answered");
}

void testGitHubClient()
{
    test::FakeGitHub github;
    app::GitHubClient client(github, QStringLiteral("client"));
    client.setApiBase(test::FakeGitHub::api(), test::FakeGitHub::web());

    std::optional<app::GitHubClient::DeviceCode> code;
    waitFor([&](auto finished) {
        client.requestDeviceCode([&, finished](auto answer, QString) {
            code = answer;
            finished();
        });
    });
    expect(code && code->userCode == "ABCD-1234", "a device code to enter in the browser");
    app::GitHubClient::TokenPoll state = app::GitHubClient::TokenPoll::Failed;
    waitFor([&](auto finished) {
        client.pollAccessToken(*code, [&, finished](auto answer, QString) {
            state = answer;
            finished();
        });
    });
    expect(state == app::GitHubClient::TokenPoll::Pending, "pending until the code is entered");
    waitFor([&](auto finished) {
        client.pollAccessToken(*code, [&, finished](auto answer, QString) {
            state = answer;
            finished();
        });
    });
    expect(state == app::GitHubClient::TokenPoll::Granted && client.token() == "alice-token",
           "then the token");

    QString repository;
    waitFor([&](auto finished) {
        client.createRepository({}, QStringLiteral("team"), {}, [&, finished](QString name, QString) {
            repository = name;
            finished();
        });
    });
    expect(repository == "alice/team", "a repository in the user's account");

    std::optional<app::GitHubClient::File> file = app::GitHubClient::File{};
    waitFor([&](auto finished) {
        client.getFile(repository, QStringLiteral("claims.json"),
                       [&, finished](auto answer, QString) {
                           file = answer;
                           finished();
                       });
    });
    expect(!file, "a file that is not there is nothing, and no error");

    QString sha;
    waitFor([&](auto finished) {
        client.putFile(repository, QStringLiteral("claims.json"), "{}", "Claims", {},
                       [&, finished](QString newSha, QString, bool) {
                           sha = newSha;
                           finished();
                       });
    });
    bool conflict = false;
    waitFor([&](auto finished) {
        client.putFile(repository, QStringLiteral("claims.json"), "{ }", "Claims",
                       QStringLiteral("stale"), [&, finished](QString, QString, bool clash) {
                           conflict = clash;
                           finished();
                       });
    });
    expect(!sha.isEmpty() && conflict, "a write over a changed file is a conflict");

    for (const char* name : {"packages/2-b.ppucchanges", "packages/1-a.ppucchanges"}) {
        waitFor([&](auto finished) {
            client.putFile(repository, QString::fromLatin1(name), "x", "Changes", {},
                           [finished](QString, QString, bool) { finished(); });
        });
    }
    std::vector<QString> names;
    waitFor([&](auto finished) {
        client.listFolder(repository, QStringLiteral("packages"),
                          [&, finished](std::vector<QString> list, QString) {
                              names = list;
                              finished();
                          });
    });
    expect(names.size() == 2 && names[0] == "1-a.ppucchanges",
           "a folder's files, in name order");
}

void testTeamThroughGitHub()
{
    test::TemporaryFolder folder;
    test::FakeGitHub github;

    app::MainWindow alice;
    alice.team()->setInteractive(false);
    alice.team()->useTransport(github, test::FakeGitHub::api(), test::FakeGitHub::web());
    expect(alice.team()->signInWithToken(QStringLiteral("alice-token")) &&
               alice.team()->login() == "alice",
           "Alice signs in to GitHub");
    expect(alice.openPath(QString::fromStdString(test::fixture("minimal-game").string())) &&
               alice.saveTo(folder.path() / "alice.ppuc"),
           "Alice opens and saves the game");
    expect(alice.team()->startTeamOnGitHub({}, QStringLiteral("minimal-team"),
                                           {QStringLiteral("bob")}),
           "Alice starts the team on GitHub");
    expect(github.collaborators["alice/minimal-team"].count("bob") == 1, "Bob is invited");
    expect(alice.game()->team()->remote == "github:alice/minimal-team",
           "the project names its repository");

    std::filesystem::copy_file(folder.path() / "alice.ppuc", folder.path() / "bob.ppuc");
    app::MainWindow bob;
    bob.team()->setInteractive(false);
    bob.team()->useTransport(github, test::FakeGitHub::api(), test::FakeGitHub::web());
    expect(bob.team()->signInWithToken(QStringLiteral("bob-token")), "Bob signs in");
    expect(bob.openPath(QString::fromStdString((folder.path() / "bob.ppuc").string())),
           "Bob opens the project file");
    expect(bob.game()->team()->member == "bob", "on GitHub, the copy is the signed-in member's");

    const std::string knocker = idOf(*alice.game(), ComponentKind::Output, 7);
    alice.applyEdit(edit::setField(*alice.game(), knocker, "maxPulseTime", value::Value::integer(25)));
    expect(alice.team()->syncClaims(), "Alice's claim goes to the repository");
    expect(bob.team()->syncClaims(), "Bob reads it");
    bob.applyEdit(edit::setField(*bob.game(), knocker, "maxPulseTime", value::Value::integer(99)));
    expect(fieldOf(*bob.game(), knocker, "maxPulseTime") == 30,
           "Bob cannot change what Alice works on");

    expect(alice.team()->shareChanges(QStringLiteral("through GitHub")), "Alice shares");
    expect(bob.team()->mergeChanges() == 1 && fieldOf(*bob.game(), knocker, "maxPulseTime") == 25,
           "Bob merges it from the repository");
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication application(argc, argv);
    // Settings of their own: the tests must not touch the editor's.
    QApplication::setOrganizationName(QStringLiteral("PPUC-tests"));
    QApplication::setApplicationName(QStringLiteral("ppuc_config_widget_tests"));
    testEditThroughTheForm();
    testAddMoveDelete();
    testSaveAndReopen();
    testSettingsPages();
    testTeamThroughAFolder();
    testGitHubClient();
    testTeamThroughGitHub();
    std::cout << "all widget tests passed\n";
    return 0;
}
