#pragma once

#include <QMainWindow>
#include <QPointer>
#include <QString>

#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "NavigationHistory.h"
#include "edit/History.h"
#include "model/Game.h"
#include "project/ProjectFile.h"
#include "validate/Checklist.h"
#include "validate/Validation.h"

class QAction;
class QCloseEvent;
class QDockWidget;
class QFileSystemWatcher;
class QTimer;
class QLabel;
class QListWidget;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace ppucconfig::app {

class ComponentEditor;
class TableEditor;
class HandbookWindow;
class WiringDiagramWindow;
class BoardsWindow;
class CollaborationWindow;
class RulesPlayfieldWindow;
class VirtualMachineWindow;

// The editor's window: the open projects as a tree on the left, a root each (boards with what is
// wired to them, then the DIP switches and the rules), the selected one's fields on the right,
// and the active project's issues the checks find below. Every change is an edit command of the core's history, so it
// can be undone.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow();
    ~MainWindow() override;

    // The folder the active project's paths are relative to: a project folder itself, the folder
    // of a project file; nothing for a project not saved yet. Of the window made last.
    [[nodiscard]] static std::optional<std::filesystem::path> currentProjectFolder();
    // The active project's file or folder, as saved; nothing for a project not saved yet. Of the
    // window made last.
    [[nodiscard]] static std::optional<std::filesystem::path> currentProjectPath();

    // Opens a project file, a zipped game folder, a game folder, a content folder or a
    // config-tool download (.tar.gz) as another project in the tree; a project file that is
    // open already is selected. False when it was not opened.
    bool openPath(const QString& path);

    // Several projects are open at once, each under a root of its own in the tree; the one
    // whose part is chosen is the active one, which the form, undo, the issues and Save act on.
    [[nodiscard]] int projectCount() const { return static_cast<int>(m_projects.size()); }
    [[nodiscard]] int activeProject() const { return m_active; }
    // Selects the project's root.
    void activateProject(int index);
    // Closes the project, after asking about unsaved changes when `ask`; false when it stays.
    bool closeProject(int index, bool ask = true);
    // The open project files are remembered (QSettings) and opened again at the next start.
    // Off until main() turns it on, so that the tests leave the user's list alone.
    void setSessionEnabled(bool enabled) { m_sessionEnabled = enabled; }
    void restoreSession();
    // Adds the game at the path (what openPath() opens) to the active project as a variant, and
    // shows where its machine differs from the project's (edit/VariantImport.h). False when
    // nothing was added.
    bool addVariantFromPath(const QString& path);
    // The folder a variant runs in from the tool, kept between runs (its state/ stays): in the
    // tool's data folder, by project and variant.
    [[nodiscard]] std::filesystem::path runFolder(const std::string& variantId) const;
    // Saves to the file and makes it the project's file; false (with a message) when it fails.
    bool saveTo(const std::filesystem::path& path);
    // Save As: saves to a new place, taking the project's own copies of VPX tables along and,
    // with `embed`, embedding a copy of each table it references outside itself (asked when
    // not given and there is one). False when it was not saved.
    bool saveToNewPlace(const std::filesystem::path& path, std::optional<bool> embed = std::nullopt);
    [[nodiscard]] bool isModified() const;

    // Another program (Claude Code, git, ppuc-config, an editor) may change the project's file or
    // folder while it is open here. The window notices it when it comes to the front and when the
    // folder changes, and asks whether to reload; Save asks before it writes over such a change.
    enum class DiskAnswer { Reload, Keep, Overwrite, Cancel };
    // Whether the active project's file or folder changed since it was opened or saved here.
    [[nodiscard]] bool changedOnDisk() const;
    // Opens the active project again from its file or folder; its unsaved edits are lost.
    bool reloadFromDisk();
    // Checks for a change and asks (or takes the tests' answer).
    void checkDisk();
    // For the tests: the answer to the next questions, instead of asking.
    void setDiskAnswer(std::optional<DiskAnswer> answer) { m_diskAnswer = answer; }
    // For the tests: how often the window asked about a change (or took the tests' answer).
    [[nodiscard]] int diskQuestions() const { return m_diskQuestions; }

    // AGENTS.md and the skills coding agents read (project/AgentFiles.h), into the repository of
    // the project folder, as `ppuc-config agents --update` writes them: the skills again, an
    // AGENTS.md there kept. False, with a message, when the project is no project folder.
    bool writeAgentFiles();
    // For the tests: called at each step of a save, while its events are handled, as the
    // watcher's timer or the window coming to the front can be.
    void setSaveStepHook(std::function<void()> hook) { m_saveStepHook = std::move(hook); }

    // Applies an edit to the game, as the form, the tree's menu and the tests make them.
    void applyEdit(edit::Command command);
    void undo();
    void redo();
    // How parts are sorted under their headings in the tree: "number" (the default) or "name".
    // Kept in the settings.
    [[nodiscard]] static QString partOrder();
    // The orders as their key and title, in the order the menu and the toolbar show them.
    [[nodiscard]] static std::vector<std::pair<QString, QString>> partOrders();
    void setPartOrder(const QString& order);
    // Adds a component of the kind under the parent and selects it; its ID, or empty.
    std::string addComponent(model::ComponentKind kind, const std::string& parentId);
    // Adds a rule of the role (runtime::kRuleEffect, kRuleGame) to the variant and selects it.
    // `blocks`: built with blocks (an empty workspace), not written in Lua.
    std::string addRule(const std::string& variantId, const std::string& role, bool blocks = false);
    // Deletes a component with everything that belongs to it, after asking when `ask`.
    bool deleteComponent(const std::string& id, bool ask = true);
    // Deletes several, one undo step.
    bool deleteComponents(const std::vector<std::string>& ids, bool ask = true);
    // Copies of the components; their IDs.
    std::vector<std::string> duplicateComponents(const std::vector<std::string>& ids);
    // A run of LEDs on a string (Add GI Run...); false with a message when positions are taken.
    bool addLedRun(const std::string& stringId, const edit::LedRun& run);
    // Rules or slides in this order (Order...).
    void orderComponents(const std::vector<std::string>& ids);
    // The parts chosen: the table's selected rows when a table is shown, else the tree's part.
    [[nodiscard]] std::vector<std::string> selectedParts() const;
    // Copies the parts, with what belongs to them, to the clipboard.
    void copyParts(const std::vector<std::string>& ids);
    // Pastes the clipboard's parts onto what is chosen; their IDs.
    std::vector<std::string> pasteParts();
    // Shows the table of all components of the kind.
    void selectTable(model::ComponentKind kind);
    // Saves wiring.md of the game; false (with a message) when it fails.
    bool saveWiring(const std::filesystem::path& path);
    // Opens the handbook at the chapter (the one about what is shown, when empty).
    void showHandbook(const QString& chapter = {});
    // The handbook's chapter about what the window shows now.
    [[nodiscard]] QString contextChapter() const;
    [[nodiscard]] HandbookWindow* handbook() const;
    void selectComponent(const std::string& id);
    // Selects a page of the game's settings (model::gamePages()), the first in the tree; with
    // `id`, the page of that component (a variant's).
    void selectPage(const std::string& page, const std::string& id = {});
    // Goes where an issue can be fixed: its component, on the page that has the field (the
    // machine's, a variant's or ppuc.ini's by task), with Show all settings switched on when the
    // field or page is an expert's, and the cursor in the field.
    void showIssue(const std::string& id, const std::string& field, int line = 0);
    // Back and forward through what the window showed, as in a web browser.
    void goBack();
    void goForward();
    [[nodiscard]] const NavigationHistory& navigation() const { return m_navigation; }
    // The settings (Settings...): the theme at once, the language from the next start.
    void editSettings();

    // The ways File -> New Project offers.
    enum class NewPath {
        // A machine converted with its original ROM: a PinMAME variant.
        OriginalRom,
        // A game of its own in Lua: a custom game's variant, its game flow on.
        CustomGame,
        // The new game wizard, from the machine's manual.
        FromManual,
        // An existing game: a project, a game folder's zip or a config-tool download.
        Open,
    };
    void newProjectOf(NewPath path);

    // For the widget tests.
    [[nodiscard]] QTreeWidget* tree() const { return m_tree; }
    [[nodiscard]] ComponentEditor* editor() const { return m_editor; }
    [[nodiscard]] TableEditor* tableEditor() const { return m_tableEditor; }
    [[nodiscard]] QListWidget* issueList() const { return m_issueList; }
    // The machine on the board simulator: the Virtual Machine window (Run menu).
    void showVirtualMachine();
    // Run -> Rules on the Playfield: a variant's Lua modes and the lamps they light.
    void showRulesPlayfield();
    // The steps to let others work on the rules (app/CollaborationWindow.h).
    void showCollaboration();
    // Run -> Boards: the IO boards on the bus (BoardsWindow), with or without a project.
    void showBoards();
    // The overview's count of a step's errors (or warnings), clicked: the Issues list shows just
    // those, and the first of them is opened.
    void showStepIssues(validate::Step step, bool errors);
    [[nodiscard]] const model::Game* game() const { return m_game ? &*m_game : nullptr; }

protected:
    void closeEvent(QCloseEvent* event) override;
    // A new theme or palette: the arrows are drawn in the text color again.
    void changeEvent(QEvent* event) override;

private:
    void createMenus();
    void newProject();
    void newGameFromManual();
    void openProjectFile();
    // A project folder (project/ProjectFile.h): the project file unpacked, for a repository.
    void openProjectFolder();
    void importGameFolder();
    void importContent();
    void importDownload();
    // config-tool's .tar.gz: a game folder archive or a content archive.
    bool openDownload(const std::filesystem::path& archive);
    // Asks which game when the export holds several; `messages` are shown with the import's.
    bool importContentFolder(const std::filesystem::path& folder,
                             std::vector<text::Message> messages = {});
    bool save();
    bool saveAs();
    bool saveAsFolder();
    // File -> Export...: one variant for the machine, all of them for the start menu, or a
    // custom game for Visual Pinball X (project/VariantExport.h).
    void showExportDialog();
    // Run: the chosen variant with ppuc-pinmame (boards, desk), or a custom game in VPX (Run.h).
    void playWithPpuc();
    void playInVpx();
    void installVpxPlugin();
    // Every variant onto a USB stick, into the games folder ppuc-menu lists there.
    void exportToStick();
    // The PUP packs a stick export left for converting, converted on a thread of their own
    // with a progress dialog (runtime/PupConvert.h).
    void convertExportedPupPacks(const std::vector<project::PupPackExport>& packs,
                                 const runtime::PupLayout& layout);
    void addVariantFrom();
    void showWiring();
    // Tools -> Convert PUP Pack for a Machine (PupConvertDialog.h).
    void convertPupPack();
    // The active project's folder, when it is saved as one (not a project file).
    [[nodiscard]] std::optional<std::filesystem::path> projectFolder() const;
    // Offers AGENTS.md and the skills once for a project folder whose repository has none.
    void offerAgentFiles();
    // The wiring as an exploded drawing, to print (app/WiringDiagramWindow.h).
    void showWiringDiagram();
    // Asks where a variant's table package goes and writes it: its file, or nothing.
    std::optional<std::filesystem::path> makeTablePackage(const std::string& variantId,
                                                          bool withoutPacks);
    // Runs an export after asking about errors, and says how it went.
    bool runExport(const std::function<project::ExportResult()>& exporter,
                   const std::filesystem::path& target);
    void showAbout();
    void showTreeMenu(const QPoint& position);
    void showLedRunDialog(const std::string& stringId);
    void showOrderDialog(model::ComponentKind kind);

    // Adds the game as a new project and selects it.
    void setGame(model::Game game, std::optional<std::filesystem::path> path, bool modified);
    // The active project's data moves out of the window's members into its slot, and another's
    // in (see m_projects).
    void parkActive();
    void unpark(int index);
    // The project the tree item belongs to, or -1.
    [[nodiscard]] int projectOf(const QTreeWidgetItem* item) const;
    [[nodiscard]] QTreeWidgetItem* rootOf(int index) const;
    // Whether the item is in the active project's subtree.
    [[nodiscard]] bool inActive(const QTreeWidgetItem* item) const;
    void saveSession() const;
    void afterEdit(const std::string& changedKey);
    void rebuildTree();
    // The choices of partOrder() as checkable actions, into the menu.
    void fillPartOrderMenu(QMenu* menu);
    // The issues of the active game; the tree is rebuilt for their marks unless told not to.
    void refreshIssues(bool rebuild = true);
    void applyIssueFilter();
    void refreshEditor();
    void updateActions();
    void updateTitle();
    // Asks what to do with unsaved changes; false when the user cancels.
    bool maySwitchAway();
    // The core's messages, translated (Translations.h).
    void showMessages(const QString& title, const std::vector<text::Message>& messages);
    [[nodiscard]] QString authorName() const;
    [[nodiscard]] std::string currentId() const;
    // A variant's table folder (project/TableFolder.h); empty while the project has no file.
    [[nodiscard]] std::filesystem::path tableFolderOf(const std::string& variantId) const;
    // The page of the game's settings the tree's current item is, or empty.
    [[nodiscard]] std::string currentPage() const;
    // The kind whose table the tree's current item is, if it is one.
    [[nodiscard]] std::optional<model::ComponentKind> currentTable() const;
    // The game's LED colors for the color picker.
    void updateGameColors();
    // The key of a tree item for the history (NavigationHistory.h), or empty; and back.
    [[nodiscard]] std::string placeOf(const QTreeWidgetItem* item) const;
    // The item's key within its project ("c:<id>", "p:<page>", ...).
    [[nodiscard]] std::string itemKey(const QTreeWidgetItem* item) const;
    [[nodiscard]] QTreeWidgetItem* itemOf(const std::string& place) const;
    void goBackOrForward(bool back);
    // The back and forward arrows in the palette's text color, so they show in a dark theme.
    void updateArrowIcons();

    // Every open project, in the tree's order. The active one's game, path and history are in
    // m_game, m_path and m_history while it is active; its slot holds them when it is not.
    struct OpenProject {
        int serial = 0;
        std::optional<model::Game> game;
        std::optional<std::filesystem::path> path;
        edit::History history;
        std::string diskStamp;
        std::string ignoredStamp;
    };
    std::vector<OpenProject> m_projects;
    int m_active = -1;
    int m_nextSerial = 1;
    bool m_sessionEnabled = false;
    // While addVariantFromPath() loads a game: setGame() keeps it here instead of opening it.
    bool m_loadingVariant = false;
    // A save is running (saveTo()): it handles events while it writes.
    bool m_saving = false;
    std::optional<model::Game> m_loadedVariant;

    std::optional<model::Game> m_game;
    // The project file the game was opened from or saved to; empty for a new or imported game.
    std::optional<std::filesystem::path> m_path;
    edit::History m_history;
    // What the project's file or folder looked like when it was opened or saved here
    // (project::diskStamp), and a later look the user chose to keep their version over.
    std::string m_diskStamp;
    std::string m_ignoredStamp;
    bool m_askingDisk = false;
    std::optional<DiskAnswer> m_diskAnswer;
    int m_diskQuestions = 0;
    std::function<void()> m_saveStepHook;
    QFileSystemWatcher* m_diskWatcher = nullptr;
    QTimer* m_diskTimer = nullptr;
    // The folders of the active project the watcher watches.
    void watchDisk();
    // Asks about a change on disk: on Save (Overwrite, Reload, Cancel) or else (Reload, Keep).
    DiskAnswer askAboutDisk(bool saving);
    NavigationHistory m_navigation;
    // While going back or forward: the place shown is not noted.
    bool m_navigating = false;
    std::vector<validate::Issue> m_issues;
    // Where config-tool downloads were unpacked; removed with the window.
    std::vector<std::filesystem::path> m_unpacked;

    QTreeWidget* m_tree = nullptr;
    QStackedWidget* m_stack = nullptr;
    ComponentEditor* m_editor = nullptr;
    TableEditor* m_tableEditor = nullptr;
    QPointer<HandbookWindow> m_handbook;
    QPointer<WiringDiagramWindow> m_wiringDiagram;
    QPointer<VirtualMachineWindow> m_virtualMachine;
    QPointer<RulesPlayfieldWindow> m_rulesPlayfield;
    QPointer<CollaborationWindow> m_collaboration;
    QAction* m_collaborate = nullptr;
    QPointer<BoardsWindow> m_boards;
    QListWidget* m_issueList = nullptr;
    QDockWidget* m_issuesDock = nullptr;
    QWidget* m_issueFilterBar = nullptr;
    QLabel* m_issueFilterLabel = nullptr;
    // The Issues list shows one step's errors (true) or warnings only.
    std::optional<std::pair<validate::Step, bool>> m_issueFilter;
    QAction* m_undo = nullptr;
    QAction* m_redo = nullptr;
    QAction* m_delete = nullptr;
    QAction* m_copy = nullptr;
    QAction* m_paste = nullptr;
    QAction* m_duplicate = nullptr;
    QAction* m_closeProject = nullptr;
    QAction* m_addVariant = nullptr;
    QAction* m_playPpuc = nullptr;
    QAction* m_playVpx = nullptr;
    QAction* m_exportStick = nullptr;
    QAction* m_writeAgents = nullptr;
    QAction* m_back = nullptr;
    QAction* m_forward = nullptr;
    // The toolbar's choices of partOrder(): by number, by name.
    std::vector<QAction*> m_orderButtons;
};

} // namespace ppucconfig::app
