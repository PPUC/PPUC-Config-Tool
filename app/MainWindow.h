#pragma once

#include <QMainWindow>
#include <QString>

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "validate/Validation.h"

class QAction;
class QCloseEvent;
class QListWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace ppucconfig::app {

class ComponentEditor;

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
    void selectComponent(const std::string& id);
    // Selects a page of the game's settings (model::gamePages()).
    void selectPage(const std::string& page);

    // For the widget tests.
    [[nodiscard]] QTreeWidget* tree() const { return m_tree; }
    [[nodiscard]] ComponentEditor* editor() const { return m_editor; }
    [[nodiscard]] QListWidget* issueList() const { return m_issueList; }
    [[nodiscard]] const model::Game* game() const { return m_game ? &*m_game : nullptr; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void createMenus();
    void newProject();
    void openProjectFile();
    void importGameFolder();
    void importContent();
    void importDownload();
    // config-tool's .tar.gz: a game folder archive or a content archive.
    bool openDownload(const std::filesystem::path& archive);
    // Asks which game when the export holds several; `messages` are shown with the import's.
    bool importContentFolder(const std::filesystem::path& folder,
                             std::vector<std::string> messages = {});
    bool save();
    bool saveAs();
    void exportToFolder();
    void exportToZip();
    void exportTo(const std::filesystem::path& target);
    void showAbout();
    void showTreeMenu(const QPoint& position);

    void setGame(model::Game game, std::optional<std::filesystem::path> path, bool modified);
    void afterEdit(const std::string& changedKey);
    void rebuildTree();
    void refreshIssues();
    void refreshEditor();
    void updateActions();
    void updateTitle();
    // Asks what to do with unsaved changes; false when the user cancels.
    bool maySwitchAway();
    void showMessages(const QString& title, const std::vector<std::string>& messages);
    [[nodiscard]] QString authorName() const;
    [[nodiscard]] std::string currentId() const;
    // The page of the game's settings the tree's current item is, or empty.
    [[nodiscard]] std::string currentPage() const;

    std::optional<model::Game> m_game;
    // The project file the game was opened from or saved to; empty for a new or imported game.
    std::optional<std::filesystem::path> m_path;
    edit::History m_history;
    std::vector<validate::Issue> m_issues;
    // Where config-tool downloads were unpacked; removed with the window.
    std::vector<std::filesystem::path> m_unpacked;

    QTreeWidget* m_tree = nullptr;
    ComponentEditor* m_editor = nullptr;
    QListWidget* m_issueList = nullptr;
    QAction* m_undo = nullptr;
    QAction* m_redo = nullptr;
    QAction* m_delete = nullptr;
};

} // namespace ppucconfig::app
