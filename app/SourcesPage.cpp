#include "SourcesPage.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

#include "Translations.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "project/ProjectFile.h"

namespace ppucconfig::app {

using model::Asset;
using model::Source;
using model::SourceKind;

namespace {

constexpr int kIndexRole = Qt::UserRole + 1;
constexpr int kFileRole = Qt::UserRole + 2;

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.rfind(prefix, 0) == 0;
}

// The columns: the manuals' table has no kind.
enum Column { Tag, Kind, Title, Link, File, Note };
int columnOf(bool manuals, Column column)
{
    return manuals ? (column < Kind ? column : column - 1) : column;
}
Column fieldOf(bool manuals, int column)
{
    return static_cast<Column>(manuals && column >= Kind ? column + 1 : column);
}

// The kinds a source of the second table may be.
const SourceKind kOtherKinds[] = {SourceKind::RuleSheet, SourceKind::Strategy, SourceKind::Other};

void warn(QWidget* parent, const QString& title, const QString& text)
{
    auto* box = new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::Ok, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

} // namespace

SourcesPage::SourcesPage(const model::Game* game, std::function<void(edit::Command)> handler,
                         QWidget* parent)
    : QWidget(parent)
    , m_game(game)
    , m_handler(std::move(handler))
    , m_list(model::sources(*game))
{
    setObjectName(QStringLiteral("sourcesPage"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* note = new QLabel(
        tr("What is known about the original game, for whoever works on it: the original manual, "
           "and the rule sheets, tips and strategies found for it. Reverse engineering the ROM "
           "and writing rules lean on them; a rule's notes and the author's handbook cite them "
           "by their tag. Kept in the project, never in the game folder."),
        this);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addWidget(createManuals());
    layout->addWidget(createSources(), 1);
    layout->addWidget(createDocuments());
}

namespace {

QString kindLabel(SourceKind kind)
{
    switch (kind) {
    case SourceKind::Manual:
        return SourcesPage::tr("Original manual");
    case SourceKind::RuleSheet:
        return SourcesPage::tr("Rule sheet");
    case SourceKind::Strategy:
        return SourcesPage::tr("Tips and strategy");
    case SourceKind::Other:
        break;
    }
    return SourcesPage::tr("Other");
}

} // namespace

QWidget* SourcesPage::createManuals()
{
    auto* box = new QGroupBox(tr("Original Manual"), this);
    auto* layout = new QVBoxLayout(box);
    auto* note = new QLabel(tr("The manual of the original machine: operations, service or parts "
                               "manual, schematics. The switch, lamp and coil tables, the "
                               "adjustments and the rules in it are where the wiring and the "
                               "rules start. A scan, a link to it, or both."),
                            box);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);
    m_manuals = new QTableWidget(0, 5, box);
    m_manuals->setObjectName(QStringLiteral("manuals"));
    m_manuals->setHorizontalHeaderLabels(
        {tr("Tag"), tr("Title"), tr("Link"), tr("File"), tr("Note")});
    fillTable(m_manuals, true);
    m_manuals->setMaximumHeight(140);
    layout->addWidget(m_manuals);

    auto* buttons = new QHBoxLayout;
    auto* addFile = new QPushButton(tr("Add Manual File..."), box);
    addFile->setObjectName(QStringLiteral("addManualFile"));
    connect(addFile, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Add Original Manual"), QString(),
            tr("Manuals (*.pdf *.png *.jpg *.jpeg *.tif *.tiff);;All files (*)"));
        if (!file.isEmpty()) {
            addSourceFile(SourceKind::Manual, io::pathFromUtf8(toUtf8(file)));
        }
    });
    auto* linkFile = new QPushButton(tr("Link Local File..."), box);
    linkFile->setObjectName(QStringLiteral("linkManualFile"));
    linkFile->setToolTip(tr("Link a file on this computer, such as a scan too big or not free "
                            "to share: it stays where it is and is not copied into the "
                            "project."));
    connect(linkFile, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Link Original Manual"), QString(),
            tr("Manuals (*.pdf *.png *.jpg *.jpeg *.tif *.tiff);;All files (*)"));
        if (!file.isEmpty()) {
            linkLocalFile(SourceKind::Manual, file);
        }
    });
    auto* addLink = new QPushButton(tr("Add Link"), box);
    connect(addLink, &QPushButton::clicked, this,
            [this] { addSourceLink(SourceKind::Manual, tr("Operations manual"), QString()); });
    auto* open = new QPushButton(tr("Open"), box);
    connect(open, &QPushButton::clicked, this, [this] { openSource(currentIndex(m_manuals)); });
    auto* remove = new QPushButton(tr("Remove"), box);
    connect(remove, &QPushButton::clicked, this,
            [this] { removeSource(currentIndex(m_manuals)); });
    for (QPushButton* button : {addFile, linkFile, addLink, open, remove}) {
        buttons->addWidget(button);
    }
    buttons->addStretch(1);
    layout->addLayout(buttons);
    return box;
}

QWidget* SourcesPage::createSources()
{
    auto* box = new QGroupBox(tr("Rule Sheets, Tips and Strategies"), this);
    auto* layout = new QVBoxLayout(box);
    auto* note = new QLabel(
        tr("Rule sheets say what the game does, strategy guides and players' tips how to play "
           "it; cheat sheets and easter eggs belong here too. Note how far to trust each, and as "
           "of when: an early rule sheet may describe an older ROM."),
        box);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);
    m_sources = new QTableWidget(0, 6, box);
    m_sources->setObjectName(QStringLiteral("sources"));
    m_sources->setHorizontalHeaderLabels(
        {tr("Tag"), tr("Kind"), tr("Title"), tr("Link"), tr("File"), tr("Note")});
    fillTable(m_sources, false);
    layout->addWidget(m_sources, 1);

    auto* buttons = new QHBoxLayout;
    auto* addLink = new QPushButton(tr("Add Link"), box);
    addLink->setObjectName(QStringLiteral("addSourceLink"));
    connect(addLink, &QPushButton::clicked, this,
            [this] { addSourceLink(SourceKind::RuleSheet, tr("Rule sheet"), QString()); });
    auto* addFile = new QPushButton(tr("Add File..."), box);
    connect(addFile, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Add Source"), QString(),
            tr("Documents (*.pdf *.txt *.md *.html *.htm *.png *.jpg);;All files (*)"));
        if (!file.isEmpty()) {
            addSourceFile(SourceKind::RuleSheet, io::pathFromUtf8(toUtf8(file)));
        }
    });
    auto* linkFile = new QPushButton(tr("Link Local File..."), box);
    linkFile->setToolTip(tr("Link a file on this computer: it stays where it is and is not "
                            "copied into the project."));
    connect(linkFile, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Link Source"), QString(),
            tr("Documents (*.pdf *.txt *.md *.html *.htm *.png *.jpg);;All files (*)"));
        if (!file.isEmpty()) {
            linkLocalFile(SourceKind::RuleSheet, file);
        }
    });
    auto* open = new QPushButton(tr("Open"), box);
    connect(open, &QPushButton::clicked, this, [this] { openSource(currentIndex(m_sources)); });
    auto* remove = new QPushButton(tr("Remove"), box);
    connect(remove, &QPushButton::clicked, this,
            [this] { removeSource(currentIndex(m_sources)); });
    for (QPushButton* button : {addLink, addFile, linkFile, open, remove}) {
        buttons->addWidget(button);
    }
    buttons->addStretch(1);
    layout->addLayout(buttons);
    return box;
}

void SourcesPage::fillTable(QTableWidget* table, bool manuals)
{
    m_filling = true;
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(columnOf(manuals, Title),
                                                    QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(columnOf(manuals, Note),
                                                    QHeaderView::Stretch);
    for (int index = 0; index < static_cast<int>(m_list.size()); ++index) {
        const Source& source = m_list[static_cast<std::size_t>(index)];
        if ((source.kind == SourceKind::Manual) != manuals) {
            continue;
        }
        const int row = table->rowCount();
        table->insertRow(row);
        const auto put = [&](Column column, const std::string& text) {
            auto* item = new QTableWidgetItem(fromUtf8(text));
            item->setData(kIndexRole, index);
            table->setItem(row, columnOf(manuals, column), item);
            return item;
        };
        put(Tag, source.tag);
        put(Title, source.title);
        const QString local = localPath(source.url);
        put(Link, source.url)
            ->setToolTip(local.isEmpty() ? fromUtf8(source.url)
                                         : tr("%1, on this computer only").arg(local));
        QTableWidgetItem* file = put(
            File, source.file.empty() ? std::string()
                                      : io::utf8FromPath(io::pathFromUtf8(source.file).filename()));
        file->setData(kFileRole, fromUtf8(source.file));
        file->setFlags(file->flags() & ~Qt::ItemIsEditable);
        put(Note, source.note)->setToolTip(fromUtf8(source.note));
        if (!manuals) {
            auto* kind = new QComboBox(table);
            for (const SourceKind each : kOtherKinds) {
                kind->addItem(kindLabel(each), static_cast<int>(each));
            }
            kind->setCurrentIndex(std::max(0, kind->findData(static_cast<int>(source.kind))));
            connect(kind, &QComboBox::currentIndexChanged, this, [this, kind, index] {
                m_list[static_cast<std::size_t>(index)].kind =
                    static_cast<SourceKind>(kind->currentData().toInt());
                emitEdit(setList(m_list));
            });
            table->setCellWidget(row, Kind, kind);
        }
    }
    connect(table, &QTableWidget::cellChanged, this,
            [this, table](int row, int column) { cellChanged(table, row, column); });
    connect(table, &QTableWidget::cellDoubleClicked, this, [this, table, manuals](int row, int column) {
        // The file is opened, not edited; so is a linked file of this computer.
        const int index = indexOf(table, row);
        if (column == columnOf(manuals, File) ||
            (column == columnOf(manuals, Link) && index >= 0 &&
             !localPath(m_list[static_cast<std::size_t>(index)].url).isEmpty())) {
            openSource(index);
        }
    });
    m_filling = false;
}

void SourcesPage::cellChanged(QTableWidget* table, int row, int column)
{
    if (m_filling) {
        return;
    }
    const int index = indexOf(table, row);
    const QTableWidgetItem* item = table->item(row, column);
    if (index < 0 || !item) {
        return;
    }
    Source& source = m_list[static_cast<std::size_t>(index)];
    const std::string text = toUtf8(item->text().trimmed());
    switch (fieldOf(table == m_manuals, column)) {
    case Tag:
        source.tag = text;
        break;
    case Title:
        source.title = text;
        break;
    case Link:
        source.url = text;
        break;
    case Note:
        source.note = text;
        break;
    case Kind:
    case File:
        return;
    }
    emitEdit(setList(m_list));
}

int SourcesPage::indexOf(QTableWidget* table, int row) const
{
    const QTableWidgetItem* item = row >= 0 ? table->item(row, 0) : nullptr;
    return item ? item->data(kIndexRole).toInt() : -1;
}

int SourcesPage::currentIndex(QTableWidget* table) const
{
    return indexOf(table, table->currentRow());
}

edit::Command SourcesPage::setList(const std::vector<Source>& list) const
{
    return edit::setField(*m_game, m_game->game().id, model::kSourcesField,
                          model::sourcesValue(list));
}

void SourcesPage::emitEdit(edit::Command command)
{
    if (!m_filling && m_handler && !command.isEmpty()) {
        m_handler(std::move(command));
    }
}

namespace {

// The next free tag of a kind: M1, M2 for manuals, R1, R2 for the others.
std::string nextTag(const std::vector<Source>& list, SourceKind kind)
{
    const char letter = kind == SourceKind::Manual ? 'M' : 'R';
    int next = 1;
    for (const Source& source : list) {
        if (source.tag.size() > 1 && source.tag[0] == letter) {
            try {
                next = std::max(next, std::stoi(source.tag.substr(1)) + 1);
            } catch (...) {
            }
        }
    }
    return std::string(1, letter) + std::to_string(next);
}

} // namespace

bool SourcesPage::addSourceFile(SourceKind kind, const std::filesystem::path& file)
{
    std::optional<std::string> bytes = io::readTextFile(file);
    const std::string name = io::utf8FromPath(file.filename());
    const std::string path = model::kManualsFolder + name;
    if (!bytes || !io::zipEntryIsSafe(path)) {
        warn(this, tr("Cannot Add"), tr("%1 cannot be read.").arg(fromUtf8(io::utf8FromPath(file))));
        return false;
    }
    Asset asset;
    asset.bytes = std::make_shared<const std::string>(std::move(*bytes));
    std::vector<Source> list = m_list;
    Source source;
    source.kind = kind;
    source.tag = nextTag(list, kind);
    source.title = io::utf8FromPath(file.stem());
    source.file = path;
    list.push_back(std::move(source));
    emitEdit(edit::combine(
        text::message(kind == SourceKind::Manual
                          ? QT_TRANSLATE_NOOP("ppucconfig::core", "Add original manual %1")
                          : QT_TRANSLATE_NOOP("ppucconfig::core", "Add source %1"),
                      name),
        {edit::setAsset(*m_game, path, std::move(asset)), setList(list)}));
    return true;
}

void SourcesPage::addSourceLink(SourceKind kind, const QString& title, const QString& url)
{
    std::vector<Source> list = m_list;
    Source source;
    source.kind = kind;
    source.tag = nextTag(list, kind);
    source.title = toUtf8(title);
    source.url = toUtf8(url.trimmed());
    list.push_back(std::move(source));
    emitEdit(edit::combine(
        text::message(kind == SourceKind::Manual
                          ? QT_TRANSLATE_NOOP("ppucconfig::core", "Add original manual %1")
                          : QT_TRANSLATE_NOOP("ppucconfig::core", "Add source %1"),
                      toUtf8(title)),
        {setList(list)}));
}

void SourcesPage::removeSource(int index)
{
    if (index < 0 || index >= static_cast<int>(m_list.size())) {
        return;
    }
    std::vector<Source> list = m_list;
    const Source removed = list[static_cast<std::size_t>(index)];
    list.erase(list.begin() + index);
    std::vector<edit::Command> commands{setList(list)};
    const bool shared = std::any_of(list.begin(), list.end(), [&](const Source& source) {
        return source.file == removed.file;
    });
    if (!removed.file.empty() && !shared) {
        commands.push_back(edit::setAsset(*m_game, removed.file, std::nullopt));
    }
    emitEdit(edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Remove source %1"),
                                         removed.title.empty() ? removed.tag : removed.title),
                           std::move(commands)));
}

void SourcesPage::openSource(int index)
{
    if (index < 0 || index >= static_cast<int>(m_list.size())) {
        return;
    }
    const Source& source = m_list[static_cast<std::size_t>(index)];
    if (!source.file.empty()) {
        openDocument(source.file);
        return;
    }
    // A file of this computer, linked and not copied: it may not be there on another one.
    const QString local = localPath(source.url);
    if (!local.isEmpty()) {
        if (!QFileInfo(local).isFile()) {
            warn(this, tr("Cannot Open"),
                 tr("%1 is not on this computer. A linked file stays where it was linked; "
                    "link it again, or add it to the project.")
                     .arg(local));
            return;
        }
        QDesktopServices::openUrl(QUrl::fromLocalFile(local));
        return;
    }
    // Otherwise a web page only: the link is the project's, typed or imported.
    const QUrl url = QUrl::fromUserInput(fromUtf8(source.url));
    if (url.isValid() && (url.scheme() == QLatin1String("https") ||
                          url.scheme() == QLatin1String("http"))) {
        QDesktopServices::openUrl(url);
    }
}

QString SourcesPage::localPath(const std::string& link)
{
    const QString text = fromUtf8(link).trimmed();
    if (text.isEmpty()) {
        return {};
    }
    if (text.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        const QUrl url(text);
        return url.isLocalFile() ? QDir::cleanPath(url.toLocalFile()) : QString();
    }
    // A path typed or pasted as it is: absolute, or from the home folder.
    if (text.startsWith(QLatin1String("~/"))) {
        return QDir::cleanPath(QDir::home().filePath(text.mid(2)));
    }
    return QDir::isAbsolutePath(text) && !text.contains(QLatin1String("://"))
               ? QDir::cleanPath(text)
               : QString();
}

void SourcesPage::linkLocalFile(SourceKind kind, const QString& file)
{
    addSourceLink(kind, QFileInfo(file).completeBaseName(),
                  QUrl::fromLocalFile(QFileInfo(file).absoluteFilePath()).toString());
}

QWidget* SourcesPage::createDocuments()
{
    auto* box = new QGroupBox(tr("Other Documents"), this);
    auto* layout = new QVBoxLayout(box);
    auto* note = new QLabel(tr("The project's other documents, for whoever works on the game: "
                               "the author's handbook, lists of names, notes."),
                            box);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);
    m_documents = new QListWidget(box);
    m_documents->setObjectName(QStringLiteral("documents"));
    m_documents->setMaximumHeight(100);
    const std::string folder = model::kManualsFolder;
    for (const Asset& asset : m_game->assets()) {
        if (!startsWith(asset.path, folder)) {
            continue;
        }
        const bool named = std::any_of(m_list.begin(), m_list.end(), [&](const Source& source) {
            return source.file == asset.path;
        });
        if (!named) {
            auto* item =
                new QListWidgetItem(fromUtf8(asset.path.substr(folder.size())), m_documents);
            item->setData(kFileRole, fromUtf8(asset.path));
        }
    }
    connect(m_documents, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        openDocument(toUtf8(item->data(kFileRole).toString()));
    });
    layout->addWidget(m_documents);
    auto* buttons = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add..."), box);
    connect(add, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Add Document"), QString(),
            tr("Documents (*.pdf *.txt *.md *.xlsx *.ods *.png *.jpg);;All files (*)"));
        if (!file.isEmpty()) {
            addDocument(io::pathFromUtf8(toUtf8(file)));
        }
    });
    auto* open = new QPushButton(tr("Open"), box);
    connect(open, &QPushButton::clicked, this, [this] {
        if (const QListWidgetItem* item = m_documents->currentItem()) {
            openDocument(toUtf8(item->data(kFileRole).toString()));
        }
    });
    auto* remove = new QPushButton(tr("Remove"), box);
    connect(remove, &QPushButton::clicked, this, [this] {
        if (const QListWidgetItem* item = m_documents->currentItem()) {
            removeDocument(toUtf8(item->data(kFileRole).toString()));
        }
    });
    buttons->addWidget(add);
    buttons->addWidget(open);
    buttons->addWidget(remove);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    return box;
}

bool SourcesPage::addDocument(const std::filesystem::path& file)
{
    std::optional<std::string> bytes = io::readTextFile(file);
    const std::string path = model::kManualsFolder + io::utf8FromPath(file.filename());
    if (!bytes || !io::zipEntryIsSafe(path)) {
        warn(this, tr("Cannot Add"), tr("%1 cannot be read.").arg(fromUtf8(io::utf8FromPath(file))));
        return false;
    }
    Asset asset;
    asset.bytes = std::make_shared<const std::string>(std::move(*bytes));
    emitEdit(edit::setAsset(*m_game, path, std::move(asset)));
    return true;
}

void SourcesPage::removeDocument(const std::string& path)
{
    emitEdit(edit::setAsset(*m_game, path, std::nullopt));
}

void SourcesPage::openDocument(const std::string& path)
{
    const auto asset = std::find_if(m_game->assets().begin(), m_game->assets().end(),
                                    [&](const Asset& a) { return a.path == path; });
    const std::optional<std::string> bytes =
        asset != m_game->assets().end() ? project::readAsset(*asset) : std::nullopt;
    if (!bytes) {
        return;
    }
    // A copy for the system's viewer: the file may be inside the project's zip.
    const QString folder = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                               .filePath(QStringLiteral("ppuc-config-documents"));
    QDir().mkpath(folder);
    const QString target = QDir(folder).filePath(QFileInfo(fromUtf8(path)).fileName());
    if (io::writeTextFile(io::pathFromUtf8(toUtf8(target)), *bytes)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    }
}

} // namespace ppucconfig::app
