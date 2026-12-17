#include "MediaPage.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <set>

#include "AssetBrowser.h"
#include "PackEditor.h"
#include "Translations.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "model/Schema.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"
#include "runtime/Packs.h"
#include "runtime/Variants.h"

namespace ppucconfig::app {

using model::Asset;
using value::Value;

namespace {

constexpr int kFileRole = Qt::UserRole + 1;
const std::string kMusicPrefix = std::string(runtime::kMusicFolder) + "/";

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

std::string lowerCase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// ppuc's names for the translites (examples/ppuc-pinmame.ini): translite-on.* or translite.*
// in the game, translite-off.* or translite-attract.* in attract mode.
bool isTranslite(const std::string& path, bool attract)
{
    if (path.find('/') != std::string::npos) {
        return false;
    }
    const std::string name = lowerCase(path);
    const std::size_t dot = name.rfind('.');
    const std::string base = dot == std::string::npos ? name : name.substr(0, dot);
    return attract ? (base == "translite-off" || base == "translite-attract")
                   : (base == "translite-on" || base == "translite");
}

bool isMusicFile(const std::string& path)
{
    return startsWith(path, kMusicPrefix) && path != runtime::kMusicTracksFile &&
           path.find('/', kMusicPrefix.size()) == std::string::npos;
}

std::string extensionOf(const std::filesystem::path& file)
{
    return lowerCase(io::utf8FromPath(file.extension()));
}

std::optional<Asset> assetFromFile(const std::filesystem::path& file)
{
    std::optional<std::string> bytes = io::readTextFile(file);
    if (!bytes) {
        return std::nullopt;
    }
    Asset asset;
    asset.bytes = std::make_shared<const std::string>(std::move(*bytes));
    return asset;
}

// Not modal: the page goes on, and nothing waits for the box to be closed.
void warn(QWidget* parent, const QString& title, const QString& text)
{
    auto* box = new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::Ok, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

QString firstLine(const std::string& text)
{
    const QString all = fromUtf8(text);
    const qsizetype newline = all.indexOf(QLatin1Char('\n'));
    return newline < 0 ? all : all.left(newline) + QStringLiteral(" ...");
}

} // namespace

MediaPage::MediaPage(const model::Game* game, std::function<void(edit::Command)> handler,
                     QWidget* parent, std::string variantId)
    : QWidget(parent)
    , m_game(game)
    , m_variantId(std::move(variantId))
    , m_handler(std::move(handler))
{
    if (m_variantId.empty()) {
        m_view.assets() = m_game->assets();
    } else {
        // The machine's shared files the variant takes, then its own over them.
        m_prefix = runtime::variantFilesPrefix(m_variantId);
        m_excluded = runtime::excludedFiles(*m_game, m_variantId);
        std::map<std::string, Asset> files;
        for (const Asset& asset : m_game->assets()) {
            if (!model::isProjectMedia(asset.path) && !m_excluded.count(asset.path)) {
                m_shared.insert(asset.path);
                files[asset.path] = asset;
            }
        }
        for (const Asset& asset : m_game->assets()) {
            if (startsWith(asset.path, m_prefix)) {
                Asset own = asset;
                own.path = asset.path.substr(m_prefix.size());
                m_own.insert(own.path);
                files[own.path] = std::move(own);
            }
        }
        for (auto& entry : files) {
            m_view.assets().push_back(std::move(entry.second));
        }
        model::setFieldAt(m_view.game().fields, "ini.Game.Rom", Value::string(rom()));
    }
    setObjectName(QStringLiteral("mediaPage"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    if (m_variantId.empty()) {
        // The machine's files are a pool: what each game uses is on its variant's page.
        auto* note = new QLabel(tr("The machine's shared files: every variant takes them into its "
                                   "game folder, unless it leaves one out on its own Media page or "
                                   "has a file of its own by the same name. A game's translites, "
                                   "music and packs are chosen on its variant's Media page."),
                                this);
        note->setWordWrap(true);
        layout->addWidget(note);
        layout->addWidget(createPacks());
        layout->addWidget(createFiles(), 1);
        fillFiles();
        return;
    }
    auto* note = new QLabel(tr("The variant's files: its own, and the machine's shared files it "
                               "takes (marked shared). Removing a shared file leaves it out of "
                               "this variant only; a file of its own takes the place of a shared "
                               "one by the same name."),
                            this);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* translites = new QGroupBox(tr("Translite"), this);
    auto* slots = new QHBoxLayout(translites);
    slots->addWidget(createTransliteSlot(false));
    slots->addWidget(createTransliteSlot(true));
    layout->addWidget(translites);
    layout->addWidget(createMusic(), 1);
    layout->addWidget(createPacks());
    layout->addWidget(createFiles());
    layout->addWidget(createLeftOut());
    fillMusic();
    fillFiles();
}

std::vector<edit::Command> MediaPage::removing(const std::vector<std::string>& paths) const
{
    std::vector<edit::Command> commands;
    std::vector<std::string> shared;
    for (const std::string& path : paths) {
        if (m_variantId.empty() || m_own.count(path)) {
            commands.push_back(setOwnAsset(path, std::nullopt));
        }
        if (!m_variantId.empty() && m_shared.count(path)) {
            shared.push_back(path);
        }
    }
    if (!shared.empty()) {
        commands.push_back(excluding(shared, true));
    }
    return commands;
}

edit::Command MediaPage::excluding(const std::vector<std::string>& paths, bool leave) const
{
    std::set<std::string> excluded = m_excluded;
    for (const std::string& path : paths) {
        if (leave) {
            excluded.insert(path);
        } else {
            excluded.erase(path);
        }
    }
    Value list = Value::list();
    for (const std::string& path : excluded) {
        list.push(Value::string(path));
    }
    return edit::setField(*m_game, m_variantId, runtime::kExcludeFiles,
                          excluded.empty() ? std::nullopt : std::optional<Value>(std::move(list)));
}

std::string MediaPage::musicOwner() const
{
    return m_variantId.empty() ? m_game->game().id : m_variantId;
}

QWidget* MediaPage::createLeftOut()
{
    auto* box = new QGroupBox(tr("Shared Files Left Out"), this);
    auto* layout = new QVBoxLayout(box);
    auto* note = new QLabel(tr("The machine's shared files this variant does not take into its "
                               "game folder."),
                            box);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);
    m_leftOut = new QListWidget(box);
    m_leftOut->setObjectName(QStringLiteral("leftOutFiles"));
    m_leftOut->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_leftOut->setMaximumHeight(90);
    for (const std::string& path : m_excluded) {
        m_leftOut->addItem(fromUtf8(path));
    }
    layout->addWidget(m_leftOut);
    auto* buttons = new QHBoxLayout;
    auto* take = new QPushButton(tr("Take Again"), box);
    take->setObjectName(QStringLiteral("takeAgain"));
    connect(take, &QPushButton::clicked, this, [this] {
        std::vector<std::string> paths;
        for (const QListWidgetItem* item : m_leftOut->selectedItems()) {
            paths.push_back(toUtf8(item->text()));
        }
        if (!paths.empty()) {
            takeAgain(paths);
        }
    });
    buttons->addWidget(take);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    box->setVisible(!m_excluded.empty());
    return box;
}

void MediaPage::takeAgain(const std::vector<std::string>& paths)
{
    if (m_variantId.empty()) {
        return;
    }
    emitEdit(edit::combine(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Take shared files again")),
        {excluding(paths, false)}));
}

edit::Command MediaPage::setOwnAsset(const std::string& path, std::optional<Asset> asset) const
{
    return edit::setAsset(*m_game, m_prefix + path, std::move(asset));
}

std::string MediaPage::rom() const
{
    if (const model::Component* variant = m_game->find(m_variantId);
        variant && variant->kind == model::ComponentKind::Variant) {
        return runtime::variantRom(*variant);
    }
    return runtime::gameRom(*m_game);
}

std::optional<std::string> MediaPage::translitePath(const model::Game& game, bool attract)
{
    std::optional<std::string> found;
    for (const Asset& asset : game.assets()) {
        // The -on/-off name before the plain one, as ppuc prefers it.
        if (isTranslite(asset.path, attract) &&
            (!found || lowerCase(asset.path).find('-') != std::string::npos)) {
            found = asset.path;
        }
    }
    return found;
}

QWidget* MediaPage::createTransliteSlot(bool attract)
{
    auto* slot = new QWidget(this);
    auto* layout = new QVBoxLayout(slot);
    layout->setContentsMargins(0, 0, 0, 0);
    const std::optional<std::string> path = translitePath(m_view, attract);
    // A shared translite of the machine says so: Remove leaves it out of this variant only.
    const QString heading =
        attract ? tr("Attract mode (translite-off)") : tr("In the game (translite-on)");
    const bool shared = path && !m_variantId.empty() && !m_own.count(*path);
    layout->addWidget(new QLabel(shared ? tr("%1 (shared)").arg(heading) : heading, slot));
    auto* preview = new QLabel(slot);
    preview->setObjectName(attract ? QStringLiteral("attractTranslite")
                                   : QStringLiteral("gameTranslite"));
    preview->setFixedSize(260, 180);
    preview->setAlignment(Qt::AlignCenter);
    preview->setFrameShape(QFrame::StyledPanel);
    (attract ? m_attractPreview : m_gamePreview) = preview;
    layout->addWidget(preview);

    if (path) {
        QPixmap pixmap;
        const auto asset = std::find_if(ownAssets().begin(), ownAssets().end(),
                                        [&](const Asset& a) { return a.path == *path; });
        const std::optional<std::string> bytes =
            asset != ownAssets().end() ? project::readAsset(*asset) : std::nullopt;
        if (bytes && pixmap.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                         static_cast<uint>(bytes->size()))) {
            preview->setPixmap(pixmap.scaled(preview->size() - QSize(4, 4), Qt::KeepAspectRatio,
                                             Qt::SmoothTransformation));
            preview->setToolTip(tr("%1, %2 x %3")
                                    .arg(fromUtf8(*path))
                                    .arg(pixmap.width())
                                    .arg(pixmap.height()));
        } else {
            preview->setText(tr("%1\n(no preview)").arg(fromUtf8(*path)));
        }
    } else {
        preview->setText(tr("None"));
    }

    auto* buttons = new QHBoxLayout;
    auto* choose = new QPushButton(path ? tr("Replace...") : tr("Choose..."), slot);
    choose->setObjectName(attract ? QStringLiteral("chooseAttractTranslite")
                                  : QStringLiteral("chooseGameTranslite"));
    connect(choose, &QPushButton::clicked, this, [this, attract] {
        const AssetPicker::Choice choice = AssetPicker::choose(
            m_game, {runtime::AssetType::Image}, tr("Choose Translite"),
            tr("Images (*.png *.jpg *.jpeg *.bmp *.webp);;All files (*)"), this);
        if (choice.entry) {
            setTranslite(attract, *choice.entry);
        } else if (choice.file) {
            setTranslite(attract, *choice.file);
        }
    });
    buttons->addWidget(choose);
    if (path) {
        auto* remove = new QPushButton(tr("Remove"), slot);
        connect(remove, &QPushButton::clicked, this, [this, attract] { removeTranslite(attract); });
        buttons->addWidget(remove);
    }
    buttons->addStretch(1);
    layout->addLayout(buttons);
    return slot;
}

bool MediaPage::setTranslite(bool attract, const std::filesystem::path& file)
{
    std::optional<Asset> asset = assetFromFile(file);
    if (!asset) {
        warn(this, tr("Cannot Read"),
                             tr("%1 cannot be read.").arg(fromUtf8(io::utf8FromPath(file))));
        return false;
    }
    const std::string path = (attract ? "translite-off" : "translite-on") + extensionOf(file);
    // The one ppuc would take instead, under another name, goes.
    std::vector<std::string> others;
    for (const Asset& existing : ownAssets()) {
        if (isTranslite(existing.path, attract) && existing.path != path) {
            others.push_back(existing.path);
        }
    }
    std::vector<edit::Command> commands = removing(others);
    commands.push_back(setOwnAsset(path, std::move(asset)));
    emitEdit(edit::combine(
        text::message(attract ? QT_TRANSLATE_NOOP("ppucconfig::core", "Change attract translite")
                              : QT_TRANSLATE_NOOP("ppucconfig::core", "Change translite")),
        std::move(commands)));
    return true;
}

void MediaPage::removeTranslite(bool attract)
{
    std::vector<std::string> gone;
    for (const Asset& existing : ownAssets()) {
        if (isTranslite(existing.path, attract)) {
            gone.push_back(existing.path);
        }
    }
    std::vector<edit::Command> commands = removing(gone);
    emitEdit(edit::combine(
        text::message(attract ? QT_TRANSLATE_NOOP("ppucconfig::core", "Remove attract translite")
                              : QT_TRANSLATE_NOOP("ppucconfig::core", "Remove translite")),
        std::move(commands)));
}

QWidget* MediaPage::createMusic()
{
    auto* box = new QGroupBox(tr("Music"), this);
    auto* layout = new QVBoxLayout(box);
    auto* note = new QLabel(tr("The titles and credits are what ppuc's song chooser shows "
                               "(music/tracks.yaml). Double-click a credit to edit it; credits "
                               "may run over several lines."),
                            box);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);
    m_music = new QTableWidget(0, 3, box);
    m_music->setObjectName(QStringLiteral("music"));
    m_music->setHorizontalHeaderLabels({tr("Title"), tr("File"), tr("Credit")});
    m_music->horizontalHeader()->setStretchLastSection(true);
    m_music->verticalHeader()->hide();
    m_music->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_music->setMinimumHeight(160);
    layout->addWidget(m_music, 1);
    connect(m_music, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (m_filling || item->column() != 0) {
            return;
        }
        setMusicTitle(toUtf8(item->data(kFileRole).toString()), item->text());
    });
    connect(m_music, &QTableWidget::cellDoubleClicked, this, [this](int row, int column) {
        if (column == 2) {
            editAttribution(row);
        } else if (column == 1) {
            listen(row);
        }
    });

    auto* buttons = new QHBoxLayout;
    auto* fromLibrary = new QPushButton(tr("From the Library..."), box);
    connect(fromLibrary, &QPushButton::clicked, this, [this] {
        const AssetPicker::Choice choice = AssetPicker::choose(
            m_game, {runtime::AssetType::Audio}, tr("Add Music"),
            tr("Audio (*.mp3 *.ogg *.wav *.flac *.opus *.m4a);;All files (*)"), this);
        if (choice.entry) {
            addMusic(*choice.entry);
        } else if (choice.file) {
            addMusic(std::vector<std::filesystem::path>{*choice.file});
        }
    });
    auto* add = new QPushButton(tr("Add..."), box);
    connect(add, &QPushButton::clicked, this, [this] {
        const QStringList files = QFileDialog::getOpenFileNames(
            this, tr("Add Music"), QString(),
            tr("Audio (*.mp3 *.ogg *.wav *.flac *.opus *.m4a);;All files (*)"));
        std::vector<std::filesystem::path> paths;
        for (const QString& file : files) {
            paths.push_back(io::pathFromUtf8(toUtf8(file)));
        }
        if (!paths.empty()) {
            addMusic(paths);
        }
    });
    auto* remove = new QPushButton(tr("Remove"), box);
    connect(remove, &QPushButton::clicked, this, [this] {
        const std::vector<std::string> files = selectedMusic();
        if (!files.empty()) {
            removeMusic(files);
        }
    });
    auto* play = new QPushButton(tr("Listen"), box);
    play->setToolTip(tr("Opens the track in the system's player (or double-click its file)."));
    connect(play, &QPushButton::clicked, this, [this] {
        if (m_music->currentRow() >= 0) {
            listen(m_music->currentRow());
        }
    });
    buttons->addWidget(add);
    buttons->addWidget(fromLibrary);
    buttons->addWidget(remove);
    buttons->addWidget(play);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    return box;
}

Value MediaPage::musicList() const
{
    // The variant's list; a project from before the music was a game's has the machine's.
    const model::Component* owner = m_game->find(musicOwner());
    const Value* music = owner ? owner->fields.find(runtime::kGameMusic) : nullptr;
    if (!music) {
        music = m_game->game().fields.find(runtime::kGameMusic);
    }
    return music && music->isList() ? *music : Value::list();
}

void MediaPage::fillMusic()
{
    m_filling = true;
    m_music->setRowCount(0);
    std::set<std::string> files;
    for (const Asset& asset : ownAssets()) {
        if (isMusicFile(asset.path)) {
            files.insert(asset.path.substr(kMusicPrefix.size()));
        }
    }
    auto addRow = [this](const std::string& file, const std::string& title,
                         const std::string& attribution, bool present) {
        const int row = m_music->rowCount();
        m_music->insertRow(row);
        auto* titleItem = new QTableWidgetItem(fromUtf8(title));
        titleItem->setData(kFileRole, fromUtf8(file));
        auto* fileItem = new QTableWidgetItem(
            present ? fromUtf8(file) : tr("%1 (the file is missing)").arg(fromUtf8(file)));
        fileItem->setFlags(fileItem->flags() & ~Qt::ItemIsEditable);
        if (!present) {
            fileItem->setForeground(QColor(0xb0, 0x20, 0x20));
        }
        auto* creditItem = new QTableWidgetItem(firstLine(attribution));
        creditItem->setFlags(creditItem->flags() & ~Qt::ItemIsEditable);
        creditItem->setToolTip(fromUtf8(attribution));
        m_music->setItem(row, 0, titleItem);
        m_music->setItem(row, 1, fileItem);
        m_music->setItem(row, 2, creditItem);
    };
    std::set<std::string> listed;
    const Value tracks = musicList();
    for (const Value& track : tracks.items()) {
        const std::string file = model::textField(track, "file");
        listed.insert(file);
        addRow(file, model::textField(track, "title"), model::textField(track, "attribution"),
               files.count(file) > 0);
    }
    for (const std::string& file : files) {
        if (!listed.count(file)) {
            addRow(file, {}, {}, true);
        }
    }
    m_music->resizeColumnToContents(0);
    m_music->resizeColumnToContents(1);
    m_filling = false;
}

std::vector<std::string> MediaPage::selectedMusic() const
{
    std::set<int> rows;
    for (const QModelIndex& index : m_music->selectionModel()->selectedRows()) {
        rows.insert(index.row());
    }
    std::vector<std::string> files;
    for (const int row : rows) {
        files.push_back(toUtf8(m_music->item(row, 0)->data(kFileRole).toString()));
    }
    return files;
}

bool MediaPage::addMusic(const std::vector<std::filesystem::path>& files)
{
    std::vector<edit::Command> commands;
    Value list = musicList();
    for (const std::filesystem::path& file : files) {
        std::optional<Asset> asset = assetFromFile(file);
        const std::string name = io::utf8FromPath(file.filename());
        if (!asset || !io::zipEntryIsSafe(kMusicPrefix + name)) {
            warn(this, tr("Cannot Add"),
                                 tr("%1 cannot be read.").arg(fromUtf8(io::utf8FromPath(file))));
            return false;
        }
        commands.push_back(setOwnAsset(kMusicPrefix + name, std::move(asset)));
        const bool listed = std::any_of(list.items().begin(), list.items().end(),
                                        [&](const Value& track) {
                                            return model::textField(track, "file") == name;
                                        });
        if (!listed) {
            Value track = Value::map();
            track.set("file", Value::string(name));
            track.set("title", Value::string(io::utf8FromPath(file.stem())));
            list.push(std::move(track));
        }
    }
    commands.push_back(edit::setField(*m_game, musicOwner(), runtime::kGameMusic, list));
    emitEdit(edit::combine(
        files.size() == 1
            ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add music"))
            : text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add %1 music files"),
                            files.size()),
        std::move(commands)));
    return true;
}

void MediaPage::removeMusic(const std::vector<std::string>& files)
{
    const std::set<std::string> gone(files.begin(), files.end());
    std::vector<std::string> paths;
    for (const std::string& file : files) {
        paths.push_back(kMusicPrefix + file);
    }
    std::vector<edit::Command> commands = removing(paths);
    Value list = Value::list();
    const Value tracks = musicList();
    for (const Value& track : tracks.items()) {
        if (!gone.count(model::textField(track, "file"))) {
            list.push(track);
        }
    }
    commands.push_back(edit::setField(*m_game, musicOwner(), runtime::kGameMusic,
                                      list.items().empty() ? std::nullopt
                                                           : std::optional<Value>(list)));
    emitEdit(edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Remove music")),
                           std::move(commands)));
}

void MediaPage::setMusicTitle(const std::string& file, const QString& title)
{
    Value list = Value::list();
    bool found = false;
    const Value tracks = musicList();
    for (Value track : tracks.items()) {
        if (model::textField(track, "file") == file) {
            track.set("title", Value::string(toUtf8(title)));
            found = true;
        }
        list.push(std::move(track));
    }
    if (!found) {
        Value track = Value::map();
        track.set("file", Value::string(file));
        track.set("title", Value::string(toUtf8(title)));
        list.push(std::move(track));
    }
    emitEdit(edit::setField(*m_game, musicOwner(), runtime::kGameMusic, list));
}

void MediaPage::setMusicAttribution(const std::string& file, const QString& attribution)
{
    Value list = Value::list();
    bool found = false;
    const std::string text = toUtf8(attribution.trimmed());
    const Value tracks = musicList();
    for (Value track : tracks.items()) {
        if (model::textField(track, "file") == file) {
            if (text.empty()) {
                track.remove("attribution");
            } else {
                track.set("attribution", Value::string(text));
            }
            found = true;
        }
        list.push(std::move(track));
    }
    if (!found) {
        Value track = Value::map();
        track.set("file", Value::string(file));
        track.set("title", Value::string(""));
        if (!text.empty()) {
            track.set("attribution", Value::string(text));
        }
        list.push(std::move(track));
    }
    emitEdit(edit::setField(*m_game, musicOwner(), runtime::kGameMusic, list));
}

void MediaPage::editAttribution(int row)
{
    const std::string file = toUtf8(m_music->item(row, 0)->data(kFileRole).toString());
    QString current;
    const Value tracks = musicList();
    for (const Value& track : tracks.items()) {
        if (model::textField(track, "file") == file) {
            current = fromUtf8(model::textField(track, "attribution"));
        }
    }
    bool ok = false;
    const QString text = QInputDialog::getMultiLineText(
        this, tr("Credit"), tr("The credit of %1, as the track's license asks for it:")
                                .arg(fromUtf8(file)),
        current, &ok);
    if (ok && text != current) {
        setMusicAttribution(file, text);
    }
}

void MediaPage::listen(int row)
{
    const std::string file = toUtf8(m_music->item(row, 0)->data(kFileRole).toString());
    const auto asset = std::find_if(ownAssets().begin(), ownAssets().end(),
                                    [&](const Asset& a) { return a.path == kMusicPrefix + file; });
    const std::optional<std::string> bytes =
        asset != ownAssets().end() ? project::readAsset(*asset) : std::nullopt;
    if (!bytes) {
        return;
    }
    // A copy for the system's player: the file may be inside a zip.
    const QString folder =
        QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
            .filePath(QStringLiteral("ppuc-config-listen"));
    QDir().mkpath(folder);
    const QString target = QDir(folder).filePath(fromUtf8(file));
    if (io::writeTextFile(io::pathFromUtf8(toUtf8(target)), *bytes)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    }
}

QWidget* MediaPage::createPacks()
{
    auto* box = new QGroupBox(tr("Sound, Video and Color Packs"), this);
    auto* layout = new QVBoxLayout(box);
    const std::string romOfGame = rom();
    auto* note = new QLabel(
        tr("An AltSound pack goes into pinmame/altsound/%1/, a colorization (Serum's .cRZ, or "
           "VNI/PAL) into pinmame/altcolor/%1/, a PUP pack into pup/pupvideos/ under its own "
           "folder name. Choose the pack's zip or its folder; it is read from there "
           "when the project is saved, so keep it until then. A project folder keeps packs, "
           "music and the table in its tables/ folder, out of the repository.")
            .arg(romOfGame.empty() ? tr("<rom>") : fromUtf8(romOfGame)),
        box);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);
    m_packs = new QListWidget(box);
    m_packs->setObjectName(QStringLiteral("packs"));
    m_packs->setMaximumHeight(90);
    for (const runtime::PackFolder& pack : runtime::packFolders(m_view)) {
        auto* item = new QListWidgetItem(
            tr("%1: %2 (%n file(s))", nullptr, static_cast<int>(pack.files))
                .arg(pack.kind == runtime::PackKind::AltSound   ? tr("AltSound")
                     : pack.kind == runtime::PackKind::AltColor ? tr("Colorization")
                                                                : tr("PUP"),
                     fromUtf8(pack.folder)),
            m_packs);
        item->setData(kFileRole, fromUtf8(pack.folder));
    }
    layout->addWidget(m_packs);
    auto* buttons = new QHBoxLayout;
    for (const auto& [kind, label] :
         {std::pair{runtime::PackKind::AltSound, tr("Add AltSound Pack...")},
          std::pair{runtime::PackKind::AltColor, tr("Add Colorization...")},
          std::pair{runtime::PackKind::Pup, tr("Add PUP Pack...")}}) {
        auto* add = new QPushButton(label, box);
        add->setEnabled(!romOfGame.empty() || kind == runtime::PackKind::Pup);
        auto* menu = new QMenu(add);
        menu->addAction(tr("From the Library..."), this, [this, kind = kind] {
            const runtime::AssetType type = kind == runtime::PackKind::AltSound
                                                ? runtime::AssetType::AltSound
                                            : kind == runtime::PackKind::AltColor
                                                ? runtime::AssetType::Colorization
                                                : runtime::AssetType::PupPack;
            const AssetPicker::Choice choice = AssetPicker::choose(
                m_game, {type}, tr("Add Pack"), tr("Zip archives (*.zip)"), this);
            if (choice.entry) {
                addPack(kind, *choice.entry);
            } else if (choice.file) {
                addPack(kind, *choice.file);
            }
        });
        menu->addAction(tr("From a Zip..."), this, [this, kind = kind] {
            const QString zip = QFileDialog::getOpenFileName(this, tr("Add Pack"), QString(),
                                                             tr("Zip archives (*.zip)"));
            if (!zip.isEmpty()) {
                addPack(kind, io::pathFromUtf8(toUtf8(zip)));
            }
        });
        menu->addAction(tr("From a Folder..."), this, [this, kind = kind] {
            const QString folder = QFileDialog::getExistingDirectory(this, tr("Add Pack"));
            if (!folder.isEmpty()) {
                addPack(kind, io::pathFromUtf8(toUtf8(folder)));
            }
        });
        if (kind != runtime::PackKind::AltColor) {
            menu->addSeparator();
            menu->addAction(tr("Empty Pack..."), this, [this, kind = kind] {
                std::string name = rom();
                if (kind == runtime::PackKind::Pup) {
                    bool ok = false;
                    name = toUtf8(QInputDialog::getText(
                                      this, tr("New PUP Pack"),
                                      tr("The pack's folder name (PUP looks the pack up by the "
                                         "ROM's name):"),
                                      QLineEdit::Normal, fromUtf8(name), &ok)
                                      .trimmed());
                    if (!ok || name.empty() || !io::zipEntryIsSafe(name) ||
                        name.find('/') != std::string::npos) {
                        return;
                    }
                }
                editPack(kind, (kind == runtime::PackKind::Pup ? "pup/pupvideos/"
                                                               : "pinmame/altsound/") +
                                   name + "/");
            });
        }
        add->setMenu(menu);
        buttons->addWidget(add);
    }
    auto* edit = new QPushButton(tr("Edit..."), box);
    edit->setObjectName(QStringLiteral("editPack"));
    edit->setToolTip(tr("The screens, playlists and triggers of a PUP pack, the sounds of an "
                        "AltSound pack."));
    const auto editCurrent = [this] {
        const QListWidgetItem* item = m_packs->currentItem();
        if (!item) {
            return;
        }
        const std::string folder = toUtf8(item->data(kFileRole).toString());
        if (startsWith(folder, "pup/")) {
            editPack(runtime::PackKind::Pup, folder);
        } else if (startsWith(folder, "pinmame/altsound/")) {
            editPack(runtime::PackKind::AltSound, folder);
        }
    };
    connect(edit, &QPushButton::clicked, this, editCurrent);
    connect(m_packs, &QListWidget::itemDoubleClicked, this, editCurrent);
    connect(m_packs, &QListWidget::currentItemChanged, edit, [edit](QListWidgetItem* item) {
        edit->setEnabled(item && !item->data(kFileRole).toString().startsWith(
                                     QLatin1String("pinmame/altcolor/")));
    });
    edit->setEnabled(false);
    buttons->addWidget(edit);
    auto* remove = new QPushButton(tr("Remove"), box);
    connect(remove, &QPushButton::clicked, this, [this] {
        if (const QListWidgetItem* item = m_packs->currentItem()) {
            removePack(toUtf8(item->data(kFileRole).toString()));
        }
    });
    buttons->addWidget(remove);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    return box;
}

bool MediaPage::addPack(runtime::PackKind kind, const std::filesystem::path& zip)
{
    std::error_code code;
    runtime::PackResult pack = std::filesystem::is_directory(zip, code)
                                   ? runtime::packFromFolder(kind, rom(), zip)
                                   : runtime::packFromZip(kind, rom(), zip);
    if (!pack.error.empty()) {
        warn(this, tr("Cannot Add"), translated(pack.errorText, pack.error));
        return false;
    }
    // In place of what the folder had.
    std::vector<std::string> gone;
    for (const Asset& existing : ownAssets()) {
        if (startsWith(existing.path, pack.folder)) {
            gone.push_back(existing.path);
        }
    }
    std::vector<edit::Command> commands = removing(gone);
    for (Asset& asset : pack.assets) {
        const std::string path = asset.path;
        commands.push_back(setOwnAsset(path, std::move(asset)));
    }
    emitEdit(edit::combine(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add pack %1"), pack.folder),
        std::move(commands)));
    return true;
}

bool MediaPage::addPack(runtime::PackKind kind, const runtime::LibraryEntry& entry)
{
    // Where this game looks for it: under its ROM, a PUP pack under its own folder name.
    const std::string folder =
        kind == runtime::PackKind::AltSound   ? "pinmame/altsound/" + rom() + "/"
        : kind == runtime::PackKind::AltColor ? "pinmame/altcolor/" + rom() + "/"
                                              : "pup/pupvideos/" + entry.name + "/";
    if (kind != runtime::PackKind::Pup && rom().empty()) {
        return false;
    }
    std::vector<std::string> gone;
    for (const Asset& existing : ownAssets()) {
        if (startsWith(existing.path, folder)) {
            gone.push_back(existing.path);
        }
    }
    std::vector<edit::Command> commands = removing(gone);
    for (Asset& asset : runtime::placedAt(*m_game, entry, folder)) {
        const std::string path = asset.path;
        commands.push_back(setOwnAsset(path, std::move(asset)));
    }
    emitEdit(edit::combine(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add pack %1"), folder),
        std::move(commands)));
    return true;
}

bool MediaPage::setTranslite(bool attract, const runtime::LibraryEntry& entry)
{
    const std::size_t dot = entry.place.rfind('.');
    const std::string path = (attract ? "translite-off" : "translite-on") +
                             (dot == std::string::npos ? std::string() : entry.place.substr(dot));
    std::vector<std::string> gone;
    for (const Asset& existing : ownAssets()) {
        if (isTranslite(existing.path, attract) && existing.path != path) {
            gone.push_back(existing.path);
        }
    }
    std::vector<edit::Command> commands = removing(gone);
    for (Asset& asset : runtime::placedAt(*m_game, entry, path)) {
        commands.push_back(setOwnAsset(path, std::move(asset)));
    }
    emitEdit(edit::combine(
        text::message(attract ? QT_TRANSLATE_NOOP("ppucconfig::core", "Change attract translite")
                              : QT_TRANSLATE_NOOP("ppucconfig::core", "Change translite")),
        std::move(commands)));
    return true;
}

bool MediaPage::addMusic(const runtime::LibraryEntry& entry)
{
    const std::string name = entry.name;
    if (!io::zipEntryIsSafe(kMusicPrefix + name)) {
        return false;
    }
    std::vector<edit::Command> commands;
    for (Asset& asset : runtime::placedAt(*m_game, entry, kMusicPrefix + name)) {
        commands.push_back(setOwnAsset(kMusicPrefix + name, std::move(asset)));
    }
    Value list = musicList();
    const bool listed =
        std::any_of(list.items().begin(), list.items().end(),
                    [&](const Value& track) { return model::textField(track, "file") == name; });
    if (!listed) {
        Value track = Value::map();
        track.set("file", Value::string(name));
        const std::size_t dot = name.rfind('.');
        track.set("title", Value::string(dot == std::string::npos ? name : name.substr(0, dot)));
        list.push(std::move(track));
    }
    commands.push_back(edit::setField(*m_game, musicOwner(), runtime::kGameMusic, list));
    emitEdit(edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add music")),
                           std::move(commands)));
    return true;
}

void MediaPage::editPack(runtime::PackKind kind, const std::string& folder)
{
    const bool exists =
        std::any_of(ownAssets().begin(), ownAssets().end(),
                    [&](const Asset& asset) { return startsWith(asset.path, folder); });
    std::vector<Asset> files;
    if (kind == runtime::PackKind::Pup) {
        PupPackEditor editor(exists ? runtime::readPupPack(ownAssets(), folder)
                                    : runtime::newPupPack(folder),
                             ownAssets(), this);
        if (editor.exec() != QDialog::Accepted) {
            return;
        }
        files = editor.changedFiles();
    } else if (kind == runtime::PackKind::AltSound) {
        AltSoundPackEditor editor(exists ? runtime::readAltSoundPack(ownAssets(), folder)
                                         : runtime::newAltSoundPack(folder),
                                  ownAssets(), this);
        if (editor.exec() != QDialog::Accepted) {
            return;
        }
        files = editor.changedFiles();
    }
    applyPackFiles(folder, std::move(files));
}

void MediaPage::applyPackFiles(const std::string& folder, std::vector<model::Asset> files)
{
    std::vector<edit::Command> commands;
    for (Asset& asset : files) {
        const std::string path = asset.path;
        commands.push_back(setOwnAsset(path, std::move(asset)));
    }
    if (commands.empty()) {
        return;
    }
    emitEdit(edit::combine(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Edit pack %1"), folder),
        std::move(commands)));
}

void MediaPage::removePack(const std::string& folder)
{
    std::vector<std::string> gone;
    for (const Asset& existing : ownAssets()) {
        if (startsWith(existing.path, folder)) {
            gone.push_back(existing.path);
        }
    }
    std::vector<edit::Command> commands = removing(gone);
    emitEdit(edit::combine(
        text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Remove pack %1"), folder),
        std::move(commands)));
}

QWidget* MediaPage::createFiles()
{
    auto* box = new QGroupBox(m_variantId.empty() ? tr("Files") : tr("Other Files"), this);
    auto* layout = new QVBoxLayout(box);
    auto* note = new QLabel(m_variantId.empty()
                                ? tr("The shared files of the game folder: translites, music, "
                                     "ROMs, colorizations. Slide pictures are chosen on their "
                                     "slides.")
                                : tr("Everything else of the game folder: ROMs, colorizations. "
                                     "Slide pictures are chosen on their slides."),
                            box);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);
    m_files = new QListWidget(box);
    m_files->setObjectName(QStringLiteral("otherFiles"));
    m_files->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_files->setMinimumHeight(120);
    layout->addWidget(m_files);
    auto* buttons = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add..."), box);
    connect(add, &QPushButton::clicked, this, &MediaPage::chooseFileToAdd);
    auto* remove = new QPushButton(tr("Remove"), box);
    connect(remove, &QPushButton::clicked, this, [this] {
        std::vector<std::string> paths;
        for (const QListWidgetItem* item : m_files->selectedItems()) {
            paths.push_back(toUtf8(item->data(kFileRole).toString()));
        }
        if (!paths.empty()) {
            removeFiles(paths);
        }
    });
    auto* save = new QPushButton(tr("Save As..."), box);
    connect(save, &QPushButton::clicked, this, &MediaPage::saveSelectedFile);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addWidget(save);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    return box;
}

void MediaPage::fillFiles()
{
    m_files->clear();
    std::vector<std::string> paths;
    // A variant's translites and music have places of their own on its page; the machine's
    // shared ones are files of the pool. Slide pictures are chosen on their slides.
    const bool variant = !m_variantId.empty();
    for (const Asset& asset : ownAssets()) {
        if ((!variant || (!isTranslite(asset.path, false) && !isTranslite(asset.path, true) &&
                          !isMusicFile(asset.path))) &&
            !runtime::isPackFile(asset.path) && !model::isProjectMedia(asset.path) &&
            !startsWith(asset.path, std::string(runtime::kSlidesFolder) + "/")) {
            paths.push_back(asset.path);
        }
    }
    std::sort(paths.begin(), paths.end());
    for (const std::string& path : paths) {
        const bool shared = variant && !m_own.count(path);
        auto* item = new QListWidgetItem(
            shared ? tr("%1 (shared)").arg(fromUtf8(path)) : fromUtf8(path), m_files);
        item->setData(kFileRole, fromUtf8(path));
    }
}

void MediaPage::chooseFileToAdd()
{
    const QString file = QFileDialog::getOpenFileName(this, tr("Add File"));
    if (file.isEmpty()) {
        return;
    }
    // The variant's ROM, or the default variant's on the machine's page (runtime/Variants.h).
    const std::string romOfGame = rom();
    const QString romName = !romOfGame.empty() ? fromUtf8(romOfGame) : QStringLiteral("<rom>");
    const QStringList folders = {QStringLiteral("pinmame/roms/"),
                                 QStringLiteral("pinmame/altcolor/%1/").arg(romName), QString()};
    bool ok = false;
    const QString folder = QInputDialog::getItem(
        this, tr("Add File"), tr("The folder of the game folder it goes in:"), folders, 0, true,
        &ok);
    if (!ok) {
        return;
    }
    QString prefix = folder.trimmed();
    if (!prefix.isEmpty() && !prefix.endsWith(QLatin1Char('/'))) {
        prefix += QLatin1Char('/');
    }
    const std::filesystem::path source = io::pathFromUtf8(toUtf8(file));
    addFile(source, toUtf8(prefix) + io::utf8FromPath(source.filename()));
}

bool MediaPage::addFile(const std::filesystem::path& file, const std::string& path)
{
    std::optional<Asset> asset = assetFromFile(file);
    if (!asset || !io::zipEntryIsSafe(path) || path == runtime::kIoBoardsFile ||
        path == runtime::kGameFile || path == runtime::kIniFile ||
        path == runtime::kMusicTracksFile || path == runtime::kSlidesFile || startsWith(path, std::string(runtime::kRulesFolder) + "/")) {
        warn(this, tr("Cannot Add"),
                             tr("%1 cannot be added as %2.")
                                 .arg(fromUtf8(io::utf8FromPath(file)), fromUtf8(path)));
        return false;
    }
    emitEdit(setOwnAsset(path, std::move(asset)));
    return true;
}

void MediaPage::removeFiles(const std::vector<std::string>& paths)
{
    std::vector<edit::Command> commands = removing(paths);
    emitEdit(edit::combine(
        paths.size() == 1
            ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Remove %1"), paths.front())
            : text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Remove %1 files"), paths.size()),
        std::move(commands)));
}

void MediaPage::saveSelectedFile()
{
    const QListWidgetItem* item = m_files->currentItem();
    if (!item) {
        return;
    }
    const std::string path = toUtf8(item->data(kFileRole).toString());
    const auto asset = std::find_if(ownAssets().begin(), ownAssets().end(),
                                    [&](const Asset& a) { return a.path == path; });
    if (asset == ownAssets().end()) {
        return;
    }
    const QString target = QFileDialog::getSaveFileName(
        this, tr("Save File"), QFileInfo(fromUtf8(path)).fileName());
    if (target.isEmpty()) {
        return;
    }
    const std::optional<std::string> bytes = project::readAsset(*asset);
    if (!bytes || !io::writeTextFile(io::pathFromUtf8(toUtf8(target)), *bytes)) {
        warn(this, tr("Cannot Save"), tr("%1 cannot be written.").arg(target));
    }
}

void MediaPage::emitEdit(edit::Command command)
{
    if (m_handler && !command.isEmpty()) {
        m_handler(std::move(command));
    }
}

} // namespace ppucconfig::app
