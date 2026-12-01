#pragma once

#include <QMainWindow>
#include <QString>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "model/Game.h"

class QCloseEvent;
class QTableWidget;
class QTableWidgetItem;
class QTreeWidget;
class QTreeWidgetItem;

namespace ppucconfig::app {

// The editor's window: the game's components as a tree on the left (boards with what is wired
// to them, then the rules), the fields of the selected one on the right.
//
// Skeleton (docs/status.md): fields are edited as text, one scalar at a time, without undo; the
// editors per kind, undo through core edit commands and the team menu follow.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow();

    // Opens a project file, a zipped game folder or a game folder; false when it was not.
    bool openPath(const QString& path);
    // Saves to the file and makes it the project's file; false (with a message) when it fails.
    bool saveTo(const std::filesystem::path& path);
    [[nodiscard]] bool isModified() const { return m_modified; }

    // For the widget tests.
    [[nodiscard]] QTreeWidget* tree() const { return m_tree; }
    [[nodiscard]] QTableWidget* fields() const { return m_fields; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void createMenus();
    void newProject();
    void openProjectFile();
    void importGameFolder();
    void importContent();
    bool save();
    bool saveAs();
    void exportToFolder();
    void exportToZip();
    void exportTo(const std::filesystem::path& target);
    void showAbout();

    void setGame(model::Game game, std::optional<std::filesystem::path> path);
    void rebuildTree();
    void showComponent(const std::string& id);
    void fieldEdited(QTableWidgetItem* item);
    void setModified(bool modified);
    void updateTitle();
    void updateStatus();
    // Asks what to do with unsaved changes; false when the user cancels.
    bool maySwitchAway();
    void showMessages(const QString& title, const std::vector<std::string>& messages);
    [[nodiscard]] QString authorName() const;

    std::optional<model::Game> m_game;
    // The project file the game was opened from or saved to; empty for a new or imported game.
    std::optional<std::filesystem::path> m_path;
    bool m_modified = false;
    std::string m_shownId;
    bool m_filling = false;

    QTreeWidget* m_tree = nullptr;
    QTableWidget* m_fields = nullptr;
};

} // namespace ppucconfig::app
