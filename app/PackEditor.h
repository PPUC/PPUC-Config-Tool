#pragma once

#include <QDialog>
#include <QString>
#include <QTableWidget>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "model/Game.h"
#include "runtime/AltSoundPack.h"
#include "runtime/PupPack.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QTabWidget;

namespace ppucconfig::app {

// A column of a pack's CSV in a CsvTable.
struct CsvColumn {
    enum class Kind {
        Text,
        // A value chosen from `choices` (value, label), or typed when `editable`.
        Choice,
        // A box: `on` when ticked, `off` when not.
        Check,
    };
    QString title;
    QString tip;
    Kind kind = Kind::Text;
    // The field's index in a line; `resolve`, when set, finds it (adding it to the header when
    // asked to: AltSound's optional columns), -1 when the file has no such column.
    std::size_t field = 0;
    std::function<int(bool add)> resolve;
    bool editable = true;
    QString on = QStringLiteral("1");
    QString off = QStringLiteral("0");
    std::function<std::vector<std::pair<QString, QString>>(std::size_t line)> choices;
};

// The rows of a pack's CSV (io::Csv) as a table: a row per line of the CSV that is a row, a
// column per CsvColumn. An edit goes into the CSV at once (through `clean`, what a field may
// hold); `edited` says so.
class CsvTable : public QTableWidget {
    Q_OBJECT

public:
    CsvTable(io::Csv* csv, std::vector<CsvColumn> columns,
             std::function<std::string(std::string_view)> clean, QWidget* parent = nullptr);

    // Builds the table anew from the CSV.
    void fill();
    [[nodiscard]] std::size_t lineAt(int row) const;
    [[nodiscard]] int rowOf(std::size_t line) const;
    // The lines of the selected rows, in order.
    [[nodiscard]] std::vector<std::size_t> selectedLines() const;
    // Only the rows with the text in a cell (case ignored); all for none.
    void setFilter(const QString& text);
    // The rows the issues are about, marked, with the issues as their tooltip.
    void markIssues(const std::vector<runtime::PackIssue>& issues, const std::string& file);
    void selectLine(std::size_t line);
    // Sets a field of a line as an edit of its cell does.
    void setField(std::size_t line, std::size_t column, const QString& value);

Q_SIGNALS:
    void edited();

private:
    [[nodiscard]] int fieldOf(std::size_t column, bool add) const;
    void cellEdited(QTableWidgetItem* item);

    io::Csv* m_csv;
    std::vector<CsvColumn> m_columns;
    std::function<std::string(std::string_view)> m_clean;
    QString m_filter;
    bool m_filling = false;
};

// The editor of a PUP pack's screens, playlists and triggers (runtime/PupPack.h), and of the
// videos in its playlists' folders. It edits a copy: changedFiles() says what to write when it
// is accepted.
class PupPackEditor : public QDialog {
    Q_OBJECT

public:
    // `assets`: the game folder's files the pack's are among, to play them.
    PupPackEditor(runtime::PupPack pack, std::vector<model::Asset> assets,
                  QWidget* parent = nullptr);

    // The pack's CSV files that changed and the files added to it, as assets of the game folder.
    [[nodiscard]] std::vector<model::Asset> changedFiles() const;
    [[nodiscard]] runtime::PupPack& pack() { return m_pack; }
    [[nodiscard]] CsvTable* triggers() const { return m_triggers; }
    [[nodiscard]] CsvTable* playlists() const { return m_playlists; }
    [[nodiscard]] CsvTable* screens() const { return m_screens; }
    [[nodiscard]] QListWidget* issueList() const { return m_issues; }
    // What the buttons do, for the tests too.
    std::size_t addTrigger();
    void addVideos(const std::string& playlist, const std::vector<std::filesystem::path>& files);
    std::size_t addPlaylist(const std::string& folder);

private:
    QWidget* createTriggers();
    QWidget* createPlaylists();
    QWidget* createScreens();
    void check();
    void removeLines(CsvTable* table, runtime::PackCsv& file);
    void play();
    [[nodiscard]] std::vector<std::pair<QString, QString>> fileChoices(std::size_t line) const;

    runtime::PupPack m_pack;
    std::vector<model::Asset> m_assets;
    std::vector<model::Asset> m_added;
    QTabWidget* m_tabs = nullptr;
    CsvTable* m_triggers = nullptr;
    CsvTable* m_playlists = nullptr;
    CsvTable* m_screens = nullptr;
    QListWidget* m_issues = nullptr;
};

// The editor of an AltSound pack's altsound.csv (runtime/AltSoundPack.h) and of its samples.
class AltSoundPackEditor : public QDialog {
    Q_OBJECT

public:
    AltSoundPackEditor(runtime::AltSoundPack pack, std::vector<model::Asset> assets,
                       QWidget* parent = nullptr);

    [[nodiscard]] std::vector<model::Asset> changedFiles() const;
    [[nodiscard]] runtime::AltSoundPack& pack() { return m_pack; }
    [[nodiscard]] CsvTable* sounds() const { return m_sounds; }
    [[nodiscard]] QListWidget* issueList() const { return m_issues; }
    // Copies the files into samples/ with a row each, from the next own ID on; the first line.
    std::size_t addSamples(const std::vector<std::filesystem::path>& files);
    void showPpucColumns(bool show);

private:
    void check();
    void play();

    runtime::AltSoundPack m_pack;
    std::vector<model::Asset> m_assets;
    std::vector<model::Asset> m_added;
    CsvTable* m_sounds = nullptr;
    QCheckBox* m_ppucColumns = nullptr;
    QListWidget* m_issues = nullptr;
};

// The file at `path` of the game folder (among `assets`, or `added`) opened in the system's
// player, from a copy: it may be inside a zip.
void openPackFile(const std::vector<model::Asset>& assets, const std::vector<model::Asset>& added,
                  const std::string& path);

} // namespace ppucconfig::app
