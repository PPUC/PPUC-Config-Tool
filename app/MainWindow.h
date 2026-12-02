#pragma once

#include <QMainWindow>
#include <QPointer>
#include <QString>

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "NavigationHistory.h"
#include "edit/History.h"
#include "model/Game.h"
#include "validate/Validation.h"

class QAction;
class QCloseEvent;
class QListWidget;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace ppucconfig::app {

class ComponentEditor;
class TableEditor;
class HandbookWindow;

// The editor's window: the game's components as a tree on the left (boards with what is wired
// to them, then the DIP switches and the rules), the selected one's fields on the right, and the
// issues the checks find below. Every change is an edit command of the core's history, so it
// can be undone.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow();
    ~MainWindow() override;

    // Opens a project file, a zipped game folder, a game folder, a content folder or a
    // config-tool download (.tar.gz); false when it was not.
    bool openPath(const QString& path);
    // Saves to the file and makes it the project's file; false (with a message) when it fails.
    bool saveTo(const std::filesystem::path& path);
    [[nodiscard]] bool isModified() const;

    // Applies an edit to the game, as the form, the tree's menu and the tests make them.
    void applyEdit(edit::Command command);
    void undo();
    void redo();
    // Adds a component of the kind under the parent and selects it; its ID, or empty.
    std::string addComponent(model::ComponentKind kind, const std::string& parentId);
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
    // Selects a page of the game's settings (model::gamePages()).
    void selectPage(const std::string& page);
    // Back and forward through what the window showed, as in a web browser.
    void goBack();
    void goForward();
    [[nodiscard]] const NavigationHistory& navigation() const { return m_navigation; }
    // The settings (Settings...): the theme at once, the language from the next start.
    void editSettings();

    // For the widget tests.
    [[nodiscard]] QTreeWidget* tree() const { return m_tree; }
    [[nodiscard]] ComponentEditor* editor() const { return m_editor; }
    [[nodiscard]] TableEditor* tableEditor() const { return m_tableEditor; }
    [[nodiscard]] QListWidget* issueList() const { return m_issueList; }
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
    void exportToFolder();
    void exportToZip();
    void showWiring();
    void exportTo(const std::filesystem::path& target);
    void showAbout();
    void showTreeMenu(const QPoint& position);
    void showLedRunDialog(const std::string& stringId);
    void showOrderDialog(model::ComponentKind kind);

    void setGame(model::Game game, std::optional<std::filesystem::path> path, bool modified);
    void afterEdit(const std::string& changedKey);
    void rebuildTree();
    void refreshIssues();
    void refreshEditor();
    void updateActions();
    void updateTitle();
    // Asks what to do with unsaved changes; false when the user cancels.
    bool maySwitchAway();
    // The core's messages, translated (Translations.h).
    void showMessages(const QString& title, const std::vector<text::Message>& messages);
    [[nodiscard]] QString authorName() const;
    [[nodiscard]] std::string currentId() const;
    // The page of the game's settings the tree's current item is, or empty.
    [[nodiscard]] std::string currentPage() const;
    // The kind whose table the tree's current item is, if it is one.
    [[nodiscard]] std::optional<model::ComponentKind> currentTable() const;
    // The game's LED colors for the color picker.
    void updateGameColors();
    // The key of a tree item for the history (NavigationHistory.h), or empty; and back.
    [[nodiscard]] std::string placeOf(const QTreeWidgetItem* item) const;
    [[nodiscard]] QTreeWidgetItem* itemOf(const std::string& place) const;
    void goBackOrForward(bool back);
    // The back and forward arrows in the palette's text color, so they show in a dark theme.
    void updateArrowIcons();

    std::optional<model::Game> m_game;
    // The project file the game was opened from or saved to; empty for a new or imported game.
    std::optional<std::filesystem::path> m_path;
    edit::History m_history;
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
    QListWidget* m_issueList = nullptr;
    QAction* m_undo = nullptr;
    QAction* m_redo = nullptr;
    QAction* m_delete = nullptr;
    QAction* m_copy = nullptr;
    QAction* m_paste = nullptr;
    QAction* m_duplicate = nullptr;
    QAction* m_back = nullptr;
    QAction* m_forward = nullptr;
};

} // namespace ppucconfig::app
