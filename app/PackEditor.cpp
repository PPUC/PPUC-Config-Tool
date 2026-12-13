#include "PackEditor.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <set>

#include "Translations.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "project/ProjectFile.h"

namespace ppucconfig::app {

namespace {

constexpr int kLineRole = Qt::UserRole + 1;
constexpr int kValueRole = Qt::UserRole + 2;
constexpr int kIssueLineRole = Qt::UserRole + 3;
constexpr int kIssueFileRole = Qt::UserRole + 4;

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

std::vector<std::pair<QString, QString>> plainChoices(const std::vector<std::string>& values)
{
    std::vector<std::pair<QString, QString>> choices;
    for (const std::string& value : values) {
        choices.emplace_back(fromUtf8(value), fromUtf8(value));
    }
    return choices;
}

QString labelOf(const std::vector<std::pair<QString, QString>>& choices, const QString& value)
{
    for (const auto& [choice, label] : choices) {
        if (choice.compare(value.trimmed(), Qt::CaseInsensitive) == 0) {
            return label;
        }
    }
    return value;
}

// A cell chosen from its column's choices, or typed where the column allows it.
class ChoiceDelegate : public QStyledItemDelegate {
public:
    ChoiceDelegate(CsvColumn column, std::function<std::size_t(int)> lineAt, QObject* parent)
        : QStyledItemDelegate(parent), m_column(std::move(column)), m_lineAt(std::move(lineAt))
    {
    }

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&,
                          const QModelIndex& index) const override
    {
        auto* box = new QComboBox(parent);
        box->setEditable(m_column.editable);
        for (const auto& [value, label] : m_column.choices(m_lineAt(index.row()))) {
            box->addItem(label, value);
        }
        return box;
    }

    void setEditorData(QWidget* editor, const QModelIndex& index) const override
    {
        auto* box = static_cast<QComboBox*>(editor);
        const QString value = index.data(kValueRole).toString();
        const int found = box->findData(value, Qt::UserRole, Qt::MatchFixedString);
        if (found >= 0) {
            box->setCurrentIndex(found);
        } else if (box->isEditable()) {
            box->setEditText(value);
        }
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model,
                      const QModelIndex& index) const override
    {
        auto* box = static_cast<QComboBox*>(editor);
        QString value = box->currentText();
        const int found = box->findText(value, Qt::MatchFixedString);
        if (found >= 0) {
            value = box->itemData(found).toString();
        }
        model->setData(index, value, kValueRole);
    }

private:
    CsvColumn m_column;
    std::function<std::size_t(int)> m_lineAt;
};

CsvColumn makeColumn(QString title, QString tip, CsvColumn::Kind kind, std::size_t field,
                     std::function<int(bool)> resolve = {})
{
    CsvColumn column;
    column.title = std::move(title);
    column.tip = std::move(tip);
    column.kind = kind;
    column.field = field;
    column.resolve = std::move(resolve);
    return column;
}

bool isAudio(const std::string& file)
{
    const QString name = fromUtf8(file).toLower();
    for (const char* extension : {".wav", ".ogg", ".mp3", ".flac"}) {
        if (name.endsWith(QLatin1String(extension))) {
            return true;
        }
    }
    return false;
}

// The file's name in the pack's folder that `wanted` names, its case ignored; empty for none.
std::string actualName(const std::vector<std::string>& files, const std::string& wanted)
{
    for (const std::string& file : files) {
        if (runtime::sameNameIgnoringCase(file, wanted)) {
            return file;
        }
    }
    return {};
}

void addFileName(std::vector<std::string>& files, const std::string& file)
{
    if (std::find(files.begin(), files.end(), file) == files.end()) {
        files.push_back(file);
        std::sort(files.begin(), files.end());
    }
}

// A file from the disk as an asset at `path`, read from there when the project is saved.
model::Asset diskAsset(const std::string& path, const std::filesystem::path& file)
{
    model::Asset asset;
    asset.path = path;
    asset.sourceFile = file;
    return asset;
}

QListWidget* createIssueList(QWidget* parent)
{
    auto* list = new QListWidget(parent);
    list->setObjectName(QStringLiteral("packIssues"));
    list->setMaximumHeight(110);
    return list;
}

void fillIssues(QListWidget* list, const std::vector<runtime::PackIssue>& issues)
{
    list->clear();
    for (const runtime::PackIssue& issue : issues) {
        auto* item = new QListWidgetItem(
            (issue.error ? CsvTable::tr("Error: %1") : CsvTable::tr("Warning: %1"))
                .arg(translated(issue.text)),
            list);
        item->setData(kIssueLineRole, static_cast<qulonglong>(issue.line));
        item->setData(kIssueFileRole, fromUtf8(issue.file));
    }
    if (issues.empty()) {
        new QListWidgetItem(CsvTable::tr("No problems found."), list);
    }
}

QPushButton* button(const QString& text, const char* name, QWidget* parent)
{
    auto* result = new QPushButton(text, parent);
    result->setObjectName(QLatin1String(name));
    return result;
}

} // namespace

void openPackFile(const std::vector<model::Asset>& assets, const std::vector<model::Asset>& added,
                  const std::string& path)
{
    const model::Asset* found = nullptr;
    for (const auto* list : {&added, &assets}) {
        for (const model::Asset& asset : *list) {
            if (!found && asset.path == path) {
                found = &asset;
            }
        }
    }
    if (!found) {
        return;
    }
    if (!found->sourceFile.empty()) {
        QDesktopServices::openUrl(
            QUrl::fromLocalFile(fromUtf8(io::utf8FromPath(found->sourceFile))));
        return;
    }
    const std::optional<std::string> bytes = project::readAsset(*found);
    if (!bytes) {
        return;
    }
    const QString folder =
        QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
            .filePath(QStringLiteral("ppuc-config-listen"));
    const std::size_t slash = path.rfind('/');
    const QString target =
        QDir(folder).filePath(fromUtf8(slash == std::string::npos ? path : path.substr(slash + 1)));
    QDir().mkpath(folder);
    if (io::writeTextFile(io::pathFromUtf8(toUtf8(target)), *bytes)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    }
}

// --- CsvTable ---------------------------------------------------------------------------------

CsvTable::CsvTable(io::Csv* csv, std::vector<CsvColumn> columns,
                   std::function<std::string(std::string_view)> clean, QWidget* parent)
    : QTableWidget(parent), m_csv(csv), m_columns(std::move(columns)), m_clean(std::move(clean))
{
    setColumnCount(static_cast<int>(m_columns.size()));
    QStringList titles;
    for (std::size_t i = 0; i < m_columns.size(); ++i) {
        titles << m_columns[i].title;
        if (m_columns[i].kind == CsvColumn::Kind::Choice) {
            setItemDelegateForColumn(
                static_cast<int>(i),
                new ChoiceDelegate(m_columns[i], [this](int row) { return lineAt(row); }, this));
        }
    }
    setHorizontalHeaderLabels(titles);
    for (std::size_t i = 0; i < m_columns.size(); ++i) {
        horizontalHeaderItem(static_cast<int>(i))->setToolTip(m_columns[i].tip);
    }
    verticalHeader()->setVisible(false);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    horizontalHeader()->setStretchLastSection(true);
    connect(this, &QTableWidget::itemChanged, this, &CsvTable::cellEdited);
    fill();
}

int CsvTable::fieldOf(std::size_t column, bool add) const
{
    const CsvColumn& spec = m_columns[column];
    return spec.resolve ? spec.resolve(add) : static_cast<int>(spec.field);
}

void CsvTable::fill()
{
    m_filling = true;
    const std::vector<std::size_t> rows = m_csv->rows();
    clearContents();
    setRowCount(static_cast<int>(rows.size()));
    for (int row = 0; row < static_cast<int>(rows.size()); ++row) {
        const std::size_t line = rows[static_cast<std::size_t>(row)];
        for (std::size_t column = 0; column < m_columns.size(); ++column) {
            const CsvColumn& spec = m_columns[column];
            const int field = fieldOf(column, false);
            const QString value =
                field < 0 ? QString()
                          : fromUtf8(m_csv->lines[line].field(static_cast<std::size_t>(field)));
            auto* item = new QTableWidgetItem;
            item->setData(kLineRole, static_cast<qulonglong>(line));
            switch (spec.kind) {
            case CsvColumn::Kind::Check:
                item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
                item->setCheckState(value.trimmed() == spec.on ? Qt::Checked : Qt::Unchecked);
                break;
            case CsvColumn::Kind::Choice:
                item->setData(kValueRole, value);
                item->setText(labelOf(spec.choices(line), value));
                break;
            case CsvColumn::Kind::Text:
                item->setText(value);
                break;
            }
            setItem(row, static_cast<int>(column), item);
        }
    }
    m_filling = false;
    setFilter(m_filter);
    resizeColumnsToContents();
    // A long name or description does not push the other columns out of sight.
    for (int column = 0; column < columnCount(); ++column) {
        setColumnWidth(column, std::min(columnWidth(column), 320));
    }
}

std::size_t CsvTable::lineAt(int row) const
{
    const QTableWidgetItem* cell = item(row, 0);
    return cell ? static_cast<std::size_t>(cell->data(kLineRole).toULongLong()) : 0;
}

int CsvTable::rowOf(std::size_t line) const
{
    for (int row = 0; row < rowCount(); ++row) {
        if (lineAt(row) == line) {
            return row;
        }
    }
    return -1;
}

std::vector<std::size_t> CsvTable::selectedLines() const
{
    std::set<std::size_t> lines;
    for (const QModelIndex& index : selectionModel()->selectedIndexes()) {
        lines.insert(lineAt(index.row()));
    }
    if (lines.empty() && currentRow() >= 0) {
        lines.insert(lineAt(currentRow()));
    }
    return {lines.begin(), lines.end()};
}

void CsvTable::setFilter(const QString& text)
{
    m_filter = text;
    for (int row = 0; row < rowCount(); ++row) {
        bool shown = text.isEmpty();
        for (int column = 0; column < columnCount() && !shown; ++column) {
            const QTableWidgetItem* cell = item(row, column);
            shown = cell && cell->text().contains(text, Qt::CaseInsensitive);
        }
        setRowHidden(row, !shown);
    }
}

void CsvTable::markIssues(const std::vector<runtime::PackIssue>& issues, const std::string& file)
{
    m_filling = true;
    std::map<int, std::pair<bool, QStringList>> marks;
    for (const runtime::PackIssue& issue : issues) {
        if (issue.file != file) {
            continue;
        }
        const int row = rowOf(issue.line);
        if (row >= 0) {
            marks[row].first = marks[row].first || issue.error;
            marks[row].second << translated(issue.text);
        }
    }
    for (int row = 0; row < rowCount(); ++row) {
        const auto found = marks.find(row);
        for (int column = 0; column < columnCount(); ++column) {
            QTableWidgetItem* cell = item(row, column);
            if (!cell) {
                continue;
            }
            if (found == marks.end()) {
                cell->setData(Qt::BackgroundRole, QVariant());
                cell->setToolTip(QString());
            } else {
                cell->setBackground(found->second.first ? QColor(220, 50, 50, 70)
                                                        : QColor(230, 180, 0, 70));
                cell->setToolTip(found->second.second.join(QLatin1Char('\n')));
            }
        }
    }
    m_filling = false;
}

void CsvTable::selectLine(std::size_t line)
{
    const int row = rowOf(line);
    if (row >= 0) {
        setRowHidden(row, false);
        setCurrentCell(row, 0);
        scrollToItem(item(row, 0));
    }
}

void CsvTable::setField(std::size_t line, std::size_t column, const QString& value)
{
    const int row = rowOf(line);
    QTableWidgetItem* cell = row >= 0 ? item(row, static_cast<int>(column)) : nullptr;
    if (!cell) {
        return;
    }
    switch (m_columns[column].kind) {
    case CsvColumn::Kind::Check:
        cell->setCheckState(value == m_columns[column].on ? Qt::Checked : Qt::Unchecked);
        break;
    case CsvColumn::Kind::Choice:
        cell->setData(kValueRole, value);
        break;
    case CsvColumn::Kind::Text:
        cell->setText(value);
        break;
    }
}

void CsvTable::cellEdited(QTableWidgetItem* cell)
{
    if (m_filling) {
        return;
    }
    const std::size_t column = static_cast<std::size_t>(cell->column());
    const CsvColumn& spec = m_columns[column];
    const std::size_t line = static_cast<std::size_t>(cell->data(kLineRole).toULongLong());
    QString value;
    switch (spec.kind) {
    case CsvColumn::Kind::Check:
        value = cell->checkState() == Qt::Checked ? spec.on : spec.off;
        break;
    case CsvColumn::Kind::Choice:
        value = cell->data(kValueRole).toString();
        break;
    case CsvColumn::Kind::Text:
        value = cell->text();
        break;
    }
    const std::string cleaned = m_clean(toUtf8(value));
    const int field = fieldOf(column, !cleaned.empty());
    if (field < 0 || line >= m_csv->lines.size()) {
        return;
    }
    m_csv->lines[line].set(static_cast<std::size_t>(field), cleaned);
    m_filling = true;
    if (spec.kind == CsvColumn::Kind::Choice) {
        cell->setData(kValueRole, fromUtf8(cleaned));
        cell->setText(labelOf(spec.choices(line), fromUtf8(cleaned)));
    } else if (spec.kind == CsvColumn::Kind::Text && fromUtf8(cleaned) != value) {
        cell->setText(fromUtf8(cleaned));
    }
    m_filling = false;
    Q_EMIT edited();
}

// --- PupPackEditor ----------------------------------------------------------------------------

PupPackEditor::PupPackEditor(runtime::PupPack pack, std::vector<model::Asset> assets,
                             QWidget* parent)
    : QDialog(parent), m_pack(std::move(pack)), m_assets(std::move(assets))
{
    setWindowTitle(tr("PUP Pack %1").arg(fromUtf8(m_pack.folder)));
    setObjectName(QStringLiteral("pupPackEditor"));
    auto* layout = new QVBoxLayout(this);
    auto* note = new QLabel(
        tr("The pack's screens, playlists and triggers, as VPX's PUP plugin reads them. A rule "
           "plays a trigger D<n> with ppuc.pupTrigger(\"D\", n, 1). Lines you do not change are "
           "written as they were; the videos and other files of the pack stay as they are."),
        this);
    note->setWordWrap(true);
    layout->addWidget(note);
    m_tabs = new QTabWidget(this);
    m_tabs->addTab(createTriggers(), tr("Triggers"));
    m_tabs->addTab(createPlaylists(), tr("Playlists"));
    m_tabs->addTab(createScreens(), tr("Screens"));
    layout->addWidget(m_tabs, 1);
    layout->addWidget(new QLabel(tr("Problems"), this));
    m_issues = createIssueList(this);
    connect(m_issues, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const std::string file = toUtf8(item->data(kIssueFileRole).toString());
        const auto line = static_cast<std::size_t>(item->data(kIssueLineRole).toULongLong());
        CsvTable* table = file == runtime::kPupTriggersFile    ? m_triggers
                          : file == runtime::kPupPlaylistsFile ? m_playlists
                          : file == runtime::kPupScreensFile   ? m_screens
                                                               : nullptr;
        if (table) {
            m_tabs->setCurrentWidget(table->parentWidget());
            table->selectLine(line);
        }
    });
    layout->addWidget(m_issues);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    check();
    resize(1100, 760);
}

std::vector<std::pair<QString, QString>> PupPackEditor::fileChoices(std::size_t line) const
{
    std::vector<std::pair<QString, QString>> choices = {
        {QString(), tr("(the playlist's next)")}};
    const std::string playlist =
        line < m_pack.triggers.csv.lines.size()
            ? m_pack.triggers.csv.lines[line].field(runtime::kTriggerPlaylist)
            : std::string();
    for (const auto& choice : plainChoices(runtime::pupPlaylistFiles(m_pack, playlist))) {
        choices.push_back(choice);
    }
    return choices;
}

QWidget* PupPackEditor::createTriggers()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    const auto screens = [this](std::size_t) {
        std::vector<std::pair<QString, QString>> choices;
        for (const std::size_t index : m_pack.screens.csv.rows()) {
            const io::CsvLine& line = m_pack.screens.csv.lines[index];
            const QString number = fromUtf8(line.field(runtime::kScreenNumber)).trimmed();
            choices.emplace_back(
                number,
                QStringLiteral("%1 %2").arg(number, fromUtf8(line.field(
                                                         runtime::kScreenDescription))));
        }
        return choices;
    };
    const auto playlists = [this](std::size_t) {
        return plainChoices(runtime::pupPlaylistFolders(m_pack));
    };
    const auto actions = [](std::size_t) {
        std::vector<std::pair<QString, QString>> choices;
        for (const std::string_view action : runtime::pupPlayActions()) {
            choices.emplace_back(fromUtf8(std::string(action)), fromUtf8(std::string(action)));
        }
        return choices;
    };
    using Kind = CsvColumn::Kind;
    std::vector<CsvColumn> columns = {
        makeColumn(tr("ID"),
                   tr("The trigger's number in the pack."), Kind::Text, runtime::kTriggerId),
        makeColumn(tr("Active"), tr("Only active triggers are loaded."), Kind::Check,
         runtime::kTriggerActive),
        makeColumn(tr("Description"), tr("What it is for: only for people."), Kind::Text,
         runtime::kTriggerDescription),
        makeColumn(tr("Trigger"),
         tr("What fires it: D<n> for ppuc.pupTrigger(\"D\", n, 1) of the rules; D0 when the pack "
            "starts."),
         Kind::Text, runtime::kTriggerTrigger),
        makeColumn(tr("Screen"), tr("The screen it plays on (screens.pup)."), Kind::Choice,
         runtime::kTriggerScreen),
        makeColumn(tr("Playlist"), tr("The folder it plays from (playlists.pup)."), Kind::Choice,
         runtime::kTriggerPlaylist),
        makeColumn(tr("File"), tr("The file it plays; none: the playlist's next."), Kind::Choice,
         runtime::kTriggerFile),
        makeColumn(tr("Volume"), tr("0 to 100; empty: the playlist's."), Kind::Text,
         runtime::kTriggerVolume),
        makeColumn(tr("Priority"), tr("A trigger plays over one of a lower priority."), Kind::Text,
         runtime::kTriggerPriority),
        makeColumn(tr("Length"), tr("Seconds it plays; 0: the file's length."), Kind::Text,
         runtime::kTriggerLength),
        makeColumn(tr("Rest Seconds"), tr("How long it does not fire again."), Kind::Text,
         runtime::kTriggerRestSeconds),
        makeColumn(tr("Action"), tr("How it plays: Loop until another plays, Normal once, ..."),
         Kind::Choice, runtime::kTriggerAction),
    };
    columns[4].choices = screens;
    columns[5].choices = playlists;
    columns[6].choices = [this](std::size_t line) { return fileChoices(line); };
    columns[11].choices = actions;
    m_triggers = new CsvTable(&m_pack.triggers.csv, std::move(columns), runtime::pupFieldText,
                              page);
    m_triggers->setObjectName(QStringLiteral("pupTriggers"));
    connect(m_triggers, &CsvTable::edited, this, &PupPackEditor::check);

    auto* tools = new QHBoxLayout;
    auto* filter = new QLineEdit(page);
    filter->setPlaceholderText(tr("Search"));
    filter->setClearButtonEnabled(true);
    connect(filter, &QLineEdit::textChanged, m_triggers, &CsvTable::setFilter);
    tools->addWidget(filter, 1);
    auto* add = button(tr("Add"), "addTrigger", page);
    connect(add, &QPushButton::clicked, this, [this] { m_triggers->selectLine(addTrigger()); });
    auto* duplicate = button(tr("Duplicate"), "duplicateTrigger", page);
    connect(duplicate, &QPushButton::clicked, this, [this] {
        std::size_t last = 0;
        for (const std::size_t line : m_triggers->selectedLines()) {
            const io::CsvLine source = m_pack.triggers.csv.lines[line];
            last = runtime::addPupTrigger(m_pack);
            io::CsvLine& copy = m_pack.triggers.csv.lines[last];
            for (std::size_t field = 0; field < source.fields.size(); ++field) {
                if (field != runtime::kTriggerId && field != runtime::kTriggerTrigger) {
                    copy.set(field, source.fields[field]);
                }
            }
        }
        m_triggers->fill();
        check();
        m_triggers->selectLine(last);
    });
    auto* remove = button(tr("Remove"), "removeTrigger", page);
    connect(remove, &QPushButton::clicked, this,
            [this] { removeLines(m_triggers, m_pack.triggers); });
    auto* play = button(tr("Play"), "playTrigger", page);
    connect(play, &QPushButton::clicked, this, &PupPackEditor::play);
    for (QPushButton* each : {add, duplicate, remove, play}) {
        tools->addWidget(each);
    }
    layout->addLayout(tools);
    layout->addWidget(m_triggers, 1);
    return page;
}

QWidget* PupPackEditor::createPlaylists()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    using Kind = CsvColumn::Kind;
    std::vector<CsvColumn> columns = {
        makeColumn(tr("Folder"), tr("The pack's folder the playlist plays from; its name is the "
                          "playlist's."),
         Kind::Choice, runtime::kPlaylistFolder),
        makeColumn(tr("Description"), tr("What it is for: only for people."), Kind::Text,
         runtime::kPlaylistDescription),
        makeColumn(tr("Screen"),
                   tr("The screen it belongs to."), Kind::Text, runtime::kPlaylistScreen),
        makeColumn(tr("Random"),
                   tr("Plays its files in a random order (AlphaSort 1)."), Kind::Check,
         runtime::kPlaylistRandom),
        makeColumn(tr("Rest Seconds"), tr("How long it does not play again."), Kind::Text,
         runtime::kPlaylistRestSeconds),
        makeColumn(tr("Volume"),
                   tr("0 to 100, for triggers without a volume of their own."), Kind::Text,
         runtime::kPlaylistVolume),
        makeColumn(tr("Priority"), tr("A file plays over one of a lower priority."), Kind::Text,
         runtime::kPlaylistPriority),
    };
    columns[0].choices = [this](std::size_t) {
        std::set<std::string> folders;
        for (const std::string& file : m_pack.files) {
            if (const std::size_t slash = file.find('/'); slash != std::string::npos) {
                folders.insert(file.substr(0, slash));
            }
        }
        return plainChoices({folders.begin(), folders.end()});
    };
    m_playlists = new CsvTable(&m_pack.playlists.csv, std::move(columns), runtime::pupFieldText,
                               page);
    m_playlists->setObjectName(QStringLiteral("pupPlaylists"));
    connect(m_playlists, &CsvTable::edited, this, &PupPackEditor::check);

    auto* tools = new QHBoxLayout;
    auto* add = button(tr("Add..."), "addPlaylist", page);
    connect(add, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString folder = QInputDialog::getText(
            this, tr("Add Playlist"), tr("The folder of the pack it plays from:"),
            QLineEdit::Normal, QString(), &ok);
        if (ok && !folder.trimmed().isEmpty()) {
            m_playlists->selectLine(addPlaylist(toUtf8(folder.trimmed())));
        }
    });
    auto* videos = button(tr("Add Videos..."), "addVideos", page);
    connect(videos, &QPushButton::clicked, this, [this] {
        const std::vector<std::size_t> lines = m_playlists->selectedLines();
        if (lines.empty()) {
            return;
        }
        const std::string playlist =
            m_pack.playlists.csv.lines[lines.front()].field(runtime::kPlaylistFolder);
        const QStringList chosen = QFileDialog::getOpenFileNames(
            this, tr("Add Videos to %1").arg(fromUtf8(playlist)), QString(),
            tr("Videos and pictures (*.mp4 *.mkv *.mov *.avi *.webm *.png *.jpg *.jpeg "
               "*.gif);;All files (*)"));
        std::vector<std::filesystem::path> files;
        for (const QString& file : chosen) {
            files.push_back(io::pathFromUtf8(toUtf8(file)));
        }
        addVideos(playlist, files);
    });
    auto* remove = button(tr("Remove"), "removePlaylist", page);
    connect(remove, &QPushButton::clicked, this,
            [this] { removeLines(m_playlists, m_pack.playlists); });
    tools->addWidget(add);
    tools->addWidget(videos);
    tools->addWidget(remove);
    tools->addStretch(1);
    layout->addLayout(tools);
    layout->addWidget(m_playlists, 1);
    return page;
}

QWidget* PupPackEditor::createScreens()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    using Kind = CsvColumn::Kind;
    std::vector<CsvColumn> columns = {
        makeColumn(tr("Number"),
                   tr("The screen's number: 2 is VPX's Backglass window."), Kind::Text,
         runtime::kScreenNumber),
        makeColumn(tr("Description"), tr("What it is for: only for people."), Kind::Text,
         runtime::kScreenDescription),
        makeColumn(tr("Mode"), tr("Show, or how it is forced on, or Off."), Kind::Choice,
         runtime::kScreenMode),
        makeColumn(tr("Background Playlist"), tr("What it shows from the start; none: nothing."),
         Kind::Choice, runtime::kScreenPlaylist),
        makeColumn(tr("Background File"),
                   tr("The file of that playlist; none: the playlist's next."),
         Kind::Text, runtime::kScreenFile),
        makeColumn(tr("Transparent"), tr("Lets what is under the screen show through (Loopit 1)."),
         Kind::Check, runtime::kScreenTransparent),
        makeColumn(tr("Volume"),
                   tr("0 to 100 (the column Priority, which VPX takes as the volume)."),
         Kind::Text, runtime::kScreenVolume),
        makeColumn(tr("Position"),
         tr("Where it is on another screen: <screen>,<x>,<y>,<width>,<height> in percent of "
            "that screen; empty: the whole window."),
         Kind::Text, runtime::kScreenCustomPos),
    };
    columns[2].choices = [](std::size_t) {
        std::vector<std::pair<QString, QString>> choices;
        for (const std::string_view mode : runtime::pupScreenModes()) {
            choices.emplace_back(fromUtf8(std::string(mode)), fromUtf8(std::string(mode)));
        }
        return choices;
    };
    columns[3].choices = [this](std::size_t) {
        std::vector<std::pair<QString, QString>> choices = {{QString(), tr("(none)")}};
        for (const auto& choice : plainChoices(runtime::pupPlaylistFolders(m_pack))) {
            choices.push_back(choice);
        }
        return choices;
    };
    m_screens = new CsvTable(&m_pack.screens.csv, std::move(columns), runtime::pupFieldText,
                             page);
    m_screens->setObjectName(QStringLiteral("pupScreens"));
    connect(m_screens, &CsvTable::edited, this, &PupPackEditor::check);

    auto* tools = new QHBoxLayout;
    auto* add = button(tr("Add"), "addScreen", page);
    connect(add, &QPushButton::clicked, this, [this] {
        const std::size_t line = runtime::addPupScreen(m_pack);
        m_screens->fill();
        check();
        m_screens->selectLine(line);
    });
    auto* remove = button(tr("Remove"), "removeScreen", page);
    connect(remove, &QPushButton::clicked, this,
            [this] { removeLines(m_screens, m_pack.screens); });
    tools->addWidget(add);
    tools->addWidget(remove);
    tools->addStretch(1);
    layout->addLayout(tools);
    layout->addWidget(m_screens, 1);
    return page;
}

std::size_t PupPackEditor::addTrigger()
{
    std::string playlist;
    if (const std::vector<std::size_t> lines = m_triggers->selectedLines(); !lines.empty()) {
        playlist = m_pack.triggers.csv.lines[lines.back()].field(runtime::kTriggerPlaylist);
    } else if (const std::vector<std::string> folders = runtime::pupPlaylistFolders(m_pack);
               !folders.empty()) {
        playlist = folders.front();
    }
    const std::size_t line = runtime::addPupTrigger(m_pack, playlist);
    m_triggers->fill();
    check();
    return line;
}

std::size_t PupPackEditor::addPlaylist(const std::string& folder)
{
    const std::vector<std::string> screens = runtime::pupScreenNumbers(m_pack);
    const std::size_t line = runtime::addPupPlaylist(m_pack, runtime::pupFieldText(folder),
                                                     screens.empty() ? "2" : screens.back());
    m_playlists->fill();
    check();
    return line;
}

void PupPackEditor::addVideos(const std::string& playlist,
                              const std::vector<std::filesystem::path>& files)
{
    // Into the playlist's folder as the pack has it.
    std::string folder = playlist;
    for (const std::string& file : m_pack.files) {
        if (const std::size_t slash = file.find('/');
            slash != std::string::npos &&
            runtime::sameNameIgnoringCase(file.substr(0, slash), playlist)) {
            folder = file.substr(0, slash);
            break;
        }
    }
    for (const std::filesystem::path& file : files) {
        const std::string name = folder + "/" + io::utf8FromPath(file.filename());
        m_added.erase(std::remove_if(m_added.begin(), m_added.end(),
                                     [&](const model::Asset& asset) {
                                         return asset.path == m_pack.folder + name;
                                     }),
                      m_added.end());
        m_added.push_back(diskAsset(m_pack.folder + name, file));
        addFileName(m_pack.files, name);
    }
    m_triggers->fill();
    check();
}

void PupPackEditor::removeLines(CsvTable* table, runtime::PackCsv& file)
{
    std::vector<std::size_t> lines = table->selectedLines();
    std::sort(lines.rbegin(), lines.rend());
    for (const std::size_t line : lines) {
        file.csv.lines.erase(file.csv.lines.begin() + static_cast<std::ptrdiff_t>(line));
    }
    table->fill();
    check();
}

void PupPackEditor::play()
{
    const std::vector<std::size_t> lines = m_triggers->selectedLines();
    if (lines.empty()) {
        return;
    }
    const io::CsvLine& line = m_pack.triggers.csv.lines[lines.front()];
    const std::string playlist = line.field(runtime::kTriggerPlaylist);
    const std::vector<std::string> files = runtime::pupPlaylistFiles(m_pack, playlist);
    std::string file = line.field(runtime::kTriggerFile);
    if (file.empty() && !files.empty()) {
        file = files.front();
    }
    const std::string name = actualName(m_pack.files, playlist + "/" + file);
    if (!name.empty()) {
        openPackFile(m_assets, m_added, m_pack.folder + name);
    }
}

void PupPackEditor::check()
{
    const std::vector<runtime::PackIssue> issues = runtime::checkPupPack(m_pack);
    fillIssues(m_issues, issues);
    m_triggers->markIssues(issues, runtime::kPupTriggersFile);
    m_playlists->markIssues(issues, runtime::kPupPlaylistsFile);
    m_screens->markIssues(issues, runtime::kPupScreensFile);
}

std::vector<model::Asset> PupPackEditor::changedFiles() const
{
    std::vector<model::Asset> files = runtime::changedPupFiles(m_pack);
    files.insert(files.end(), m_added.begin(), m_added.end());
    return files;
}

// --- AltSoundPackEditor -----------------------------------------------------------------------

AltSoundPackEditor::AltSoundPackEditor(runtime::AltSoundPack pack,
                                       std::vector<model::Asset> assets, QWidget* parent)
    : QDialog(parent), m_pack(std::move(pack)), m_assets(std::move(assets))
{
    setWindowTitle(tr("AltSound Pack %1").arg(fromUtf8(m_pack.folder)));
    setObjectName(QStringLiteral("altSoundPackEditor"));
    auto* layout = new QVBoxLayout(this);
    if (!m_pack.unsupported.empty()) {
        auto* note = new QLabel(translated(m_pack.unsupported), this);
        note->setWordWrap(true);
        layout->addWidget(note);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
        return;
    }
    auto* note = new QLabel(
        tr("The pack's altsound.csv: a row per sound command (the ID) and the sample it plays; "
           "several rows of one ID play one of their samples at random. A rule sends a command "
           "with ppuc.soundCommand(id); a game's own sounds take IDs from 0x1000 up. Rows you do "
           "not change are written as they were; altsound.ini and the samples stay as they "
           "are."),
        this);
    note->setWordWrap(true);
    layout->addWidget(note);

    const auto resolver = [this](const char* name) {
        return [this, name](bool add) { return runtime::altSoundColumn(m_pack, name, add); };
    };
    using Kind = CsvColumn::Kind;
    std::vector<CsvColumn> columns = {
        makeColumn(tr("ID"), tr("The sound command, hex (0x1000)."), Kind::Text, 0),
        makeColumn(tr("Name"), tr("What it is: only for people."), Kind::Text, 6),
        makeColumn(tr("File"),
                   tr("The sample, relative to the pack's folder; - for none."), Kind::Choice,
         7),
        makeColumn(tr("Channel"),
         tr("Music (0) plays one at a time and loops; a jingle (1) pauses or ducks the music; a "
            "sound effect (-1) plays over everything."),
         Kind::Choice, 1),
        makeColumn(tr("Gain"), tr("Its volume, 0 to 100."), Kind::Text, 3),
        makeColumn(tr("Duck"),
         tr("The music's volume while it plays, 0 to 100; below 0: the music is paused."),
         Kind::Text, 2),
        makeColumn(tr("Loop"), tr("Plays it again and again (LOOP 100)."), Kind::Check, 4),
        makeColumn(tr("Stop"), tr("Stops the music (STOP 1)."), Kind::Check, 5),
        makeColumn(tr("Group"),
                   tr("A sound of the group stops the one of it that plays."), Kind::Text, 0,
         resolver("GROUP")),
        makeColumn(tr("Stops"),
                   tr("What it stops first: music, jingle, sfx, all, or groups (1|2)."),
         Kind::Text, 0, resolver("STOPS")),
        makeColumn(tr("Loop Start"),
                   tr("Where a loop starts, in frames of the file."), Kind::Text, 0,
         resolver("LOOP_START")),
        makeColumn(tr("Loop End"), tr("Where a loop ends, in frames of the file."), Kind::Text, 0,
         resolver("LOOP_END")),
        makeColumn(tr("Ducks"),
                   tr("What Duck lowers: music, jingle or both (music|jingle)."), Kind::Text,
         0, resolver("DUCKS")),
        makeColumn(tr("Duck Attack"),
                   tr("Milliseconds the ducking takes to set in."), Kind::Text, 0,
         resolver("DUCK_ATTACK")),
        makeColumn(tr("Duck Hold"), tr("The ducking ends this many milliseconds after the start."),
         Kind::Text, 0, resolver("DUCK_HOLD")),
        makeColumn(tr("Duck Release"), tr("Milliseconds the ducking takes to end."), Kind::Text, 0,
         resolver("DUCK_RELEASE")),
    };
    columns[2].choices = [this](std::size_t) {
        std::vector<std::pair<QString, QString>> choices = {{QStringLiteral("-"), tr("- (none)")}};
        for (const std::string& file : m_pack.files) {
            if (isAudio(file)) {
                choices.emplace_back(fromUtf8(file), fromUtf8(file));
            }
        }
        return choices;
    };
    columns[6].on = QStringLiteral("100");
    columns[3].editable = false;
    columns[3].choices = [](std::size_t) {
        return std::vector<std::pair<QString, QString>>{
            {QStringLiteral("-1"), tr("Sound effect (-1)")},
            {QStringLiteral("0"), tr("Music (0)")},
            {QStringLiteral("1"), tr("Jingle (1)")}};
    };
    m_sounds = new CsvTable(&m_pack.csv.csv, std::move(columns), runtime::altSoundFieldText,
                            this);
    m_sounds->setObjectName(QStringLiteral("altSoundRows"));
    connect(m_sounds, &CsvTable::edited, this, &AltSoundPackEditor::check);

    auto* tools = new QHBoxLayout;
    auto* filter = new QLineEdit(this);
    filter->setPlaceholderText(tr("Search"));
    filter->setClearButtonEnabled(true);
    connect(filter, &QLineEdit::textChanged, m_sounds, &CsvTable::setFilter);
    tools->addWidget(filter, 1);
    m_ppucColumns = new QCheckBox(tr("PPUC's Columns"), this);
    m_ppucColumns->setObjectName(QStringLiteral("ppucColumns"));
    m_ppucColumns->setToolTip(
        tr("Groups, stops, loop points and ducking ramps: columns PPUC's libaltsound reads "
           "after FNAME. Other AltSound players leave them out."));
    connect(m_ppucColumns, &QCheckBox::toggled, this, &AltSoundPackEditor::showPpucColumns);
    tools->addWidget(m_ppucColumns);
    auto* add = button(tr("Add Samples..."), "addSamples", this);
    connect(add, &QPushButton::clicked, this, [this] {
        const QStringList chosen = QFileDialog::getOpenFileNames(
            this, tr("Add Samples"), QString(),
            tr("Sounds (*.wav *.ogg *.mp3 *.flac);;All files (*)"));
        std::vector<std::filesystem::path> files;
        for (const QString& file : chosen) {
            files.push_back(io::pathFromUtf8(toUtf8(file)));
        }
        if (!files.empty()) {
            m_sounds->selectLine(addSamples(files));
        }
    });
    auto* duplicate = button(tr("Duplicate"), "duplicateSound", this);
    connect(duplicate, &QPushButton::clicked, this, [this] {
        std::size_t last = 0;
        for (const std::size_t line : m_sounds->selectedLines()) {
            io::CsvLine copy;
            copy.fields = m_pack.csv.csv.lines[line].fields;
            m_pack.csv.csv.lines.push_back(std::move(copy));
            last = m_pack.csv.csv.lines.size() - 1;
        }
        m_sounds->fill();
        check();
        m_sounds->selectLine(last);
    });
    auto* remove = button(tr("Remove"), "removeSound", this);
    connect(remove, &QPushButton::clicked, this, [this] {
        std::vector<std::size_t> lines = m_sounds->selectedLines();
        std::sort(lines.rbegin(), lines.rend());
        for (const std::size_t line : lines) {
            m_pack.csv.csv.lines.erase(m_pack.csv.csv.lines.begin() +
                                       static_cast<std::ptrdiff_t>(line));
        }
        m_sounds->fill();
        check();
    });
    auto* play = button(tr("Play"), "playSound", this);
    connect(play, &QPushButton::clicked, this, &AltSoundPackEditor::play);
    for (QPushButton* each : {add, duplicate, remove, play}) {
        tools->addWidget(each);
    }
    layout->addLayout(tools);
    layout->addWidget(m_sounds, 1);
    layout->addWidget(new QLabel(tr("Problems"), this));
    m_issues = createIssueList(this);
    connect(m_issues, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (item->data(kIssueLineRole).isValid()) {
            m_sounds->selectLine(
                static_cast<std::size_t>(item->data(kIssueLineRole).toULongLong()));
        }
    });
    layout->addWidget(m_issues);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    // PPUC's columns are shown when the file has one of them.
    bool ppuc = false;
    for (std::size_t i = runtime::kAltSoundClassicColumns; i < runtime::altSoundColumns().size();
         ++i) {
        ppuc = ppuc || runtime::altSoundColumn(m_pack, runtime::altSoundColumns()[i]) >= 0;
    }
    m_ppucColumns->setChecked(ppuc);
    showPpucColumns(ppuc);
    check();
    resize(1100, 760);
}

void AltSoundPackEditor::showPpucColumns(bool show)
{
    if (!m_sounds) {
        return;
    }
    for (int column = 8; column < m_sounds->columnCount(); ++column) {
        m_sounds->setColumnHidden(column, !show);
    }
    if (m_ppucColumns && m_ppucColumns->isChecked() != show) {
        m_ppucColumns->setChecked(show);
    }
}

std::size_t AltSoundPackEditor::addSamples(const std::vector<std::filesystem::path>& files)
{
    std::size_t first = m_pack.csv.csv.lines.size();
    unsigned long id = runtime::nextAltSoundId(m_pack);
    for (const std::filesystem::path& file : files) {
        const std::string name = "samples/" + io::utf8FromPath(file.filename());
        m_added.erase(std::remove_if(m_added.begin(), m_added.end(),
                                     [&](const model::Asset& asset) {
                                         return asset.path == m_pack.folder + name;
                                     }),
                      m_added.end());
        m_added.push_back(diskAsset(m_pack.folder + name, file));
        addFileName(m_pack.files, name);
        runtime::addAltSoundRow(m_pack, id++, io::utf8FromPath(file.stem()), name);
    }
    m_sounds->fill();
    check();
    return first;
}

void AltSoundPackEditor::play()
{
    const std::vector<std::size_t> lines = m_sounds->selectedLines();
    if (lines.empty()) {
        return;
    }
    std::string file = m_pack.csv.csv.lines[lines.front()].field(
        static_cast<std::size_t>(runtime::altSoundColumn(m_pack, "FNAME")));
    std::replace(file.begin(), file.end(), '\\', '/');
    if (!file.empty() && file != "-") {
        openPackFile(m_assets, m_added, m_pack.folder + file);
    }
}

void AltSoundPackEditor::check()
{
    const std::vector<runtime::PackIssue> issues = runtime::checkAltSoundPack(m_pack);
    fillIssues(m_issues, issues);
    m_sounds->markIssues(issues, runtime::kAltSoundCsvFile);
}

std::vector<model::Asset> AltSoundPackEditor::changedFiles() const
{
    std::vector<model::Asset> files = runtime::changedAltSoundFiles(m_pack);
    files.insert(files.end(), m_added.begin(), m_added.end());
    return files;
}

} // namespace ppucconfig::app
