#pragma once

#include <QWidget>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "model/Sources.h"

class QListWidget;
class QTableWidget;

namespace ppucconfig::app {

// The machine's page "Manual and Sources" (model/Sources.h): the original manual, the rule
// sheets, tips and strategy guides found for the game, each a link, a document of the project
// or both, with a tag to cite it by; and the project's other documents (the author's handbook,
// lists). Nothing of it goes into the game folder. Every change is an edit command.
class SourcesPage : public QWidget {
    Q_OBJECT

public:
    SourcesPage(const model::Game* game, std::function<void(edit::Command)> handler,
                QWidget* parent = nullptr);

    // What the buttons do, for the tests too. A file becomes a document of the project.
    bool addSourceFile(model::SourceKind kind, const std::filesystem::path& file);
    void addSourceLink(model::SourceKind kind, const QString& title, const QString& url);
    // A file of this computer as the source's link (a file: URL), not copied into the project:
    // a scan too big or not free to share. Opened where it is.
    void linkLocalFile(model::SourceKind kind, const QString& file);
    // The local file a link names (file: URL, absolute path or ~/path), else empty.
    [[nodiscard]] static QString localPath(const std::string& link);
    // `index` into model::sources(); its document goes too unless another source names it.
    void removeSource(int index);
    void openSource(int index);
    // A document no source names.
    bool addDocument(const std::filesystem::path& file);
    void openDocument(const std::string& path);
    void removeDocument(const std::string& path);

    [[nodiscard]] QTableWidget* manualTable() const { return m_manuals; }
    [[nodiscard]] QTableWidget* sourceTable() const { return m_sources; }
    [[nodiscard]] QListWidget* documentList() const { return m_documents; }

private:
    QWidget* createManuals();
    QWidget* createSources();
    QWidget* createDocuments();
    void fillTable(QTableWidget* table, bool manuals);
    void cellChanged(QTableWidget* table, int row, int column);
    // The row's index into m_list.
    [[nodiscard]] int indexOf(QTableWidget* table, int row) const;
    [[nodiscard]] int currentIndex(QTableWidget* table) const;
    [[nodiscard]] edit::Command setList(const std::vector<model::Source>& list) const;
    void emitEdit(edit::Command command);

    const model::Game* m_game;
    std::function<void(edit::Command)> m_handler;
    std::vector<model::Source> m_list;
    bool m_filling = false;
    QTableWidget* m_manuals = nullptr;
    QTableWidget* m_sources = nullptr;
    QListWidget* m_documents = nullptr;
};

} // namespace ppucconfig::app
