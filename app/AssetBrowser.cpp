#include "AssetBrowser.h"

#include <QAudioOutput>
#include <QBuffer>
#include <QNativeGestureEvent>
#include <QWheelEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaPlayer>
#include <QPixmap>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoWidget>

#ifdef PPUC_CONFIG_PDF
#include <QPdfDocument>
#include <QPdfView>
#endif

#include <algorithm>
#include <cmath>

#include "ComponentEditor.h"
#include "ZoomPicture.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "project/ProjectFile.h"

namespace ppucconfig::app {

using runtime::AssetRole;
using runtime::AssetType;
using runtime::LibraryEntry;

namespace {

constexpr int kIdRole = Qt::UserRole;
constexpr int kThumbnail = 112;

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

const model::Asset* assetAt(const model::Game& game, const std::string& path)
{
    const auto it = std::find_if(game.assets().begin(), game.assets().end(),
                                 [&](const model::Asset& asset) { return asset.path == path; });
    return it == game.assets().end() ? nullptr : &*it;
}

} // namespace

QString AssetBrowser::typeName(AssetType type)
{
    switch (type) {
    case AssetType::Rom:
        return tr("ROM");
    case AssetType::AltSound:
        return tr("AltSound pack");
    case AssetType::Colorization:
        return tr("Colorization");
    case AssetType::PupPack:
        return tr("PUP pack");
    case AssetType::Scoreboard:
        return tr("Scoreboard");
    case AssetType::Backglass:
        return tr("Backglass");
    case AssetType::Table:
        return tr("VPX table");
    case AssetType::Image:
        return tr("Picture");
    case AssetType::Video:
        return tr("Video");
    case AssetType::Audio:
        return tr("Sound");
    case AssetType::Document:
        return tr("Document");
    case AssetType::Other:
        break;
    }
    return tr("File");
}

QString AssetBrowser::usage(const model::Game& game, const LibraryEntry& entry)
{
    const model::Component* variant = entry.owner.empty() ? nullptr : game.find(entry.owner);
    const QString owner =
        variant ? ComponentEditor::componentLabel(*variant) : tr("the machine");
    switch (entry.role) {
    case AssetRole::Rom:
        return tr("ROM of %1").arg(owner);
    case AssetRole::Pack:
        return tr("%1 of %2").arg(typeName(entry.type), owner);
    case AssetRole::Scoreboard:
        return tr("Scoreboard of %1").arg(owner);
    case AssetRole::Translite:
        return tr("Translite of %1").arg(owner);
    case AssetRole::TransliteAttract:
        return tr("Attract mode translite of %1").arg(owner);
    case AssetRole::Backglass:
        return tr("Backglass of %1").arg(owner);
    case AssetRole::Table:
        return tr("Table of %1").arg(owner);
    case AssetRole::Music:
        return tr("Music of %1").arg(owner);
    case AssetRole::SlideImage: {
        if (entry.usedBy.empty()) {
            return tr("Slide picture, shown by no slide");
        }
        QStringList slides;
        for (const std::string& title : entry.usedBy) {
            slides << fromUtf8(title);
        }
        return tr("Picture of the slides %1").arg(slides.join(QStringLiteral(", ")));
    }
    case AssetRole::MenuImage:
        return tr("Start menu card of %1").arg(owner);
    case AssetRole::Handbook:
        return variant ? tr("Player's handbook of %1").arg(owner) : tr("Author's handbook");
    case AssetRole::Manual:
    case AssetRole::Document: {
        if (entry.usedBy.empty()) {
            return tr("Document of the project");
        }
        QStringList sources;
        for (const std::string& title : entry.usedBy) {
            sources << fromUtf8(title);
        }
        return entry.role == AssetRole::Manual
                   ? tr("Original manual: %1").arg(sources.join(QStringLiteral(", ")))
                   : tr("Source: %1").arg(sources.join(QStringLiteral(", ")));
    }
    case AssetRole::ProjectPicture:
        return tr("Picture of the project (playfield, locations)");
    case AssetRole::File:
        break;
    }
    return tr("File in the game folder of %1").arg(owner);
}

AssetBrowser::AssetBrowser(const model::Game* game, std::vector<AssetType> types, QWidget* parent)
    : QWidget(parent)
    , m_game(game)
    , m_types(std::move(types))
{
    setObjectName(QStringLiteral("assetBrowser"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* filters = new QHBoxLayout;
    m_filter = new QComboBox(this);
    m_filter->setObjectName(QStringLiteral("assetType"));
    m_filter->addItem(tr("All types"), -1);
    for (int type = 0; type <= static_cast<int>(AssetType::Other); ++type) {
        if (m_types.empty() ||
            std::find(m_types.begin(), m_types.end(), static_cast<AssetType>(type)) !=
                m_types.end()) {
            m_filter->addItem(typeName(static_cast<AssetType>(type)), type);
        }
    }
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search by name"));
    m_search->setClearButtonEnabled(true);
    filters->addWidget(m_filter);
    filters->addWidget(m_search, 1);
    layout->addLayout(filters);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    m_grid = new QListWidget(splitter);
    m_grid->setObjectName(QStringLiteral("assetGrid"));
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setIconSize(QSize(kThumbnail, kThumbnail));
    m_grid->setGridSize(QSize(kThumbnail + 40, kThumbnail + 44));
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setWordWrap(true);
    m_grid->setUniformItemSizes(true);

    auto* side = new QWidget(splitter);
    auto* sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    m_preview = new QStackedWidget(side);
    m_preview->setMinimumSize(260, 200);
    m_picture = new QLabel(m_preview);
    m_picture->setAlignment(Qt::AlignCenter);
    m_picture->setWordWrap(true);
    m_video = new QVideoWidget(m_preview);
    m_packFiles = new QListWidget(m_preview);
    m_packFiles->setObjectName(QStringLiteral("packFiles"));
    m_preview->addWidget(m_picture);
    m_preview->addWidget(m_video);
    m_preview->addWidget(m_packFiles);
    // A picture zooms, for reading a scanned page; so does a PDF where Qt PDF is built in.
    m_zoomPicture = new ZoomPicture(m_preview);
    m_zoomPicture->setObjectName(QStringLiteral("picturePreview"));
    m_zoomPicture->setLeftButtonPans(true);
    m_preview->addWidget(m_zoomPicture);
#ifdef PPUC_CONFIG_PDF
    m_pdf = new QPdfDocument(this);
    m_pdfBuffer = new QBuffer(this);
    m_pdfView = new QPdfView(m_preview);
    m_pdfView->setObjectName(QStringLiteral("pdfPreview"));
    m_pdfView->setDocument(m_pdf);
    m_pdfView->setPageMode(QPdfView::PageMode::MultiPage);
    m_pdfView->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    m_pdfView->viewport()->installEventFilter(this);
    m_preview->addWidget(m_pdfView);
#endif
    sideLayout->addWidget(m_preview, 1);
    m_zoomBar = new ZoomBar(side);
    m_zoomBar->setObjectName(QStringLiteral("previewZoom"));
    m_zoomBar->hide();
    connect(m_zoomBar, &ZoomBar::zoomRequested, this, &AssetBrowser::zoomBy);
    connect(m_zoomPicture, &ZoomPicture::zoomChanged, m_zoomBar, &ZoomBar::setZoom);
#ifdef PPUC_CONFIG_PDF
    connect(m_pdfView, &QPdfView::zoomFactorChanged, m_zoomBar, &ZoomBar::setZoom);
#endif
    connect(m_preview, &QStackedWidget::currentChanged, this, [this] {
        m_zoomBar->setVisible(m_preview->currentWidget() == m_zoomPicture ||
                              (m_pdfView && m_preview->currentWidget() == m_pdfView));
    });
    sideLayout->addWidget(m_zoomBar);
    m_controls = new QWidget(side);
    auto* controls = new QHBoxLayout(m_controls);
    controls->setContentsMargins(0, 0, 0, 0);
    m_play = new QPushButton(style()->standardIcon(QStyle::SP_MediaPlay), tr("Play"), m_controls);
    auto* stopButton =
        new QPushButton(style()->standardIcon(QStyle::SP_MediaStop), tr("Stop"), m_controls);
    controls->addWidget(m_play);
    controls->addWidget(stopButton);
    controls->addStretch(1);
    m_controls->hide();
    sideLayout->addWidget(m_controls);
    m_details = new QLabel(side);
    m_details->setObjectName(QStringLiteral("assetDetails"));
    m_details->setWordWrap(true);
    m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
    sideLayout->addWidget(m_details);
    splitter->addWidget(m_grid);
    splitter->addWidget(side);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    layout->addWidget(splitter, 1);

    connect(m_filter, &QComboBox::currentIndexChanged, this, [this](int) { fill(); });
    connect(m_search, &QLineEdit::textChanged, this, [this] { fill(); });
    connect(m_grid, &QListWidget::currentItemChanged, this, [this] {
        preview();
        Q_EMIT currentChanged();
    });
    connect(m_grid, &QListWidget::itemActivated, this, [this] {
        if (const std::optional<LibraryEntry> entry = current()) {
            Q_EMIT activated(*entry);
        }
    });
    connect(m_packFiles, &QListWidget::currentTextChanged, this, [this] {
        if (QListWidgetItem* item = m_packFiles->currentItem()) {
            previewFile(toUtf8(item->data(kIdRole).toString()));
        }
    });
    connect(m_play, &QPushButton::clicked, this, [this] {
        if (m_player) {
            m_player->play();
        }
    });
    connect(stopButton, &QPushButton::clicked, this, [this] { stop(); });

    m_entries = m_game ? runtime::library(*m_game) : std::vector<LibraryEntry>();
    fill();
}

AssetBrowser::~AssetBrowser()
{
    stop();
}

void AssetBrowser::fill()
{
    const int type = m_filter->currentData().toInt();
    const QString search = m_search->text().trimmed();
    const std::string selected = current() ? current()->id : std::string();
    m_grid->clear();
    for (const LibraryEntry& entry : m_entries) {
        const bool allowed =
            m_types.empty() ||
            std::find(m_types.begin(), m_types.end(), entry.type) != m_types.end();
        if (!allowed || (type >= 0 && static_cast<int>(entry.type) != type)) {
            continue;
        }
        const QString name = fromUtf8(entry.name);
        if (!search.isEmpty() && !name.contains(search, Qt::CaseInsensitive)) {
            continue;
        }
        auto* item = new QListWidgetItem(iconOf(entry), name, m_grid);
        item->setData(kIdRole, fromUtf8(entry.id));
        item->setToolTip(typeName(entry.type) + QStringLiteral("\n") + usage(*m_game, entry));
    }
    if (!selected.empty()) {
        selectEntry(selected);
    }
}

QIcon AssetBrowser::iconOf(const LibraryEntry& entry)
{
    if (entry.type == AssetType::Image && !entry.paths.empty()) {
        if (const auto cached = m_thumbnails.find(entry.id); cached != m_thumbnails.end()) {
            return cached->second;
        }
        QPixmap pixmap;
        if (const model::Asset* asset = assetAt(*m_game, entry.paths.front())) {
            if (const std::optional<std::string> bytes = project::readAsset(*asset)) {
                pixmap.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                    static_cast<uint>(bytes->size()));
            }
        }
        if (!pixmap.isNull()) {
            const QIcon icon(pixmap.scaled(kThumbnail, kThumbnail, Qt::KeepAspectRatio,
                                           Qt::SmoothTransformation));
            m_thumbnails[entry.id] = icon;
            return icon;
        }
    }
    switch (entry.type) {
    case AssetType::AltSound:
    case AssetType::Colorization:
    case AssetType::PupPack:
    case AssetType::Scoreboard:
        return style()->standardIcon(QStyle::SP_DirIcon);
    case AssetType::Video:
        return style()->standardIcon(QStyle::SP_MediaPlay);
    case AssetType::Audio:
        return style()->standardIcon(QStyle::SP_MediaVolume);
    case AssetType::Rom:
        return style()->standardIcon(QStyle::SP_DriveCDIcon);
    case AssetType::Document:
        return style()->standardIcon(QStyle::SP_FileDialogDetailedView);
    default:
        return style()->standardIcon(QStyle::SP_FileIcon);
    }
}

std::optional<LibraryEntry> AssetBrowser::current() const
{
    const QListWidgetItem* item = m_grid ? m_grid->currentItem() : nullptr;
    if (!item) {
        return std::nullopt;
    }
    const std::string id = toUtf8(item->data(kIdRole).toString());
    for (const LibraryEntry& entry : m_entries) {
        if (entry.id == id) {
            return entry;
        }
    }
    return std::nullopt;
}

void AssetBrowser::selectEntry(const std::string& id)
{
    for (int i = 0; i < m_grid->count(); ++i) {
        if (toUtf8(m_grid->item(i)->data(kIdRole).toString()) == id) {
            m_grid->setCurrentRow(i);
            return;
        }
    }
}

void AssetBrowser::preview()
{
    stop();
    m_controls->hide();
    const std::optional<LibraryEntry> entry = current();
    if (!entry) {
        m_picture->clear();
        m_preview->setCurrentWidget(m_picture);
        m_details->clear();
        return;
    }
    m_details->setText(
        QStringLiteral("<b>%1</b><br>%2<br>%3<br><i>%4</i>")
            .arg(fromUtf8(entry->name).toHtmlEscaped(), typeName(entry->type),
                 tr("%n file(s)", nullptr, static_cast<int>(entry->paths.size())),
                 usage(*m_game, *entry).toHtmlEscaped()));
    if (entry->paths.size() > 1 || (!entry->place.empty() && entry->place.back() == '/')) {
        // A pack: its files, each to preview.
        m_packFiles->clear();
        for (const std::string& path : entry->paths) {
            const std::size_t at = path.find(entry->place);
            auto* item = new QListWidgetItem(
                fromUtf8(at == std::string::npos ? path : path.substr(at + entry->place.size())),
                m_packFiles);
            item->setData(kIdRole, fromUtf8(path));
        }
        m_packFiles->sortItems();
        m_preview->setCurrentWidget(m_packFiles);
        return;
    }
    if (!entry->paths.empty()) {
        previewFile(entry->paths.front());
    }
}

void AssetBrowser::previewFile(const std::string& path)
{
    stop();
    const AssetType type = runtime::assetTypeOf(path);
    const model::Asset* asset = assetAt(*m_game, path);
    const std::optional<std::string> bytes =
        asset ? project::readAsset(*asset) : std::optional<std::string>();
    if (type == AssetType::Image) {
        QPixmap pixmap;
        if (bytes) {
            pixmap.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                static_cast<uint>(bytes->size()));
        }
        if (m_preview->currentWidget() == m_packFiles) {
            return;
        }
        if (!pixmap.isNull()) {
            m_zoomPicture->setPicture(pixmap);
            m_preview->setCurrentWidget(m_zoomPicture);
        } else {
            m_picture->setText(tr("No preview"));
            m_preview->setCurrentWidget(m_picture);
        }
        return;
    }
#ifdef PPUC_CONFIG_PDF
    const bool pdf = path.size() > 4 && (path.compare(path.size() - 4, 4, ".pdf") == 0 ||
                                         path.compare(path.size() - 4, 4, ".PDF") == 0);
    if (pdf && bytes && m_preview->currentWidget() != m_packFiles) {
        m_pdf->close();
        m_pdfBuffer->close();
        m_pdfBuffer->setData(QByteArray(bytes->data(), static_cast<qsizetype>(bytes->size())));
        m_pdfBuffer->open(QIODevice::ReadOnly);
        m_pdf->load(m_pdfBuffer);
        if (m_pdf->status() == QPdfDocument::Status::Ready) {
            m_pdfView->setZoomMode(QPdfView::ZoomMode::FitToWidth);
            m_preview->setCurrentWidget(m_pdfView);
            return;
        }
    }
#endif
    if ((type == AssetType::Video || type == AssetType::Audio) && bytes) {
        // A copy the player can open: the file may be inside a zip.
        const QString folder =
            QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                .filePath(QStringLiteral("ppuc-config-preview"));
        QDir().mkpath(folder);
        const std::size_t slash = path.rfind('/');
        const QString target = QDir(folder).filePath(
            fromUtf8(slash == std::string::npos ? path : path.substr(slash + 1)));
        if (!io::writeTextFile(io::pathFromUtf8(toUtf8(target)), *bytes)) {
            return;
        }
        if (!m_player) {
            m_player = new QMediaPlayer(this);
            m_audio = new QAudioOutput(this);
            m_player->setAudioOutput(m_audio);
            m_player->setVideoOutput(m_video);
        }
        m_player->setSource(QUrl::fromLocalFile(target));
        m_controls->show();
        if (type == AssetType::Video) {
            m_preview->setCurrentWidget(m_video);
        } else if (m_preview->currentWidget() != m_packFiles) {
            m_picture->setPixmap(style()->standardIcon(QStyle::SP_MediaVolume).pixmap(64, 64));
            m_preview->setCurrentWidget(m_picture);
        }
        return;
    }
    if (m_preview->currentWidget() != m_packFiles) {
        m_picture->setText(tr("No preview"));
        m_preview->setCurrentWidget(m_picture);
    }
}

bool AssetBrowser::showsPdf() const
{
    return m_pdfView && m_preview->currentWidget() == m_pdfView;
}

void AssetBrowser::zoomBy(double factor)
{
    if (m_preview->currentWidget() == m_zoomPicture) {
        m_zoomPicture->setZoom(factor > 0 ? m_zoomPicture->zoom() * factor : 1.0);
        return;
    }
#ifdef PPUC_CONFIG_PDF
    if (showsPdf()) {
        if (factor <= 0) {
            m_pdfView->setZoomMode(QPdfView::ZoomMode::FitToWidth);
        } else {
            const double zoom =
                std::clamp(m_pdfView->zoomFactor() * factor, 0.25, ZoomPicture::kMaxZoom);
            m_pdfView->setZoomMode(QPdfView::ZoomMode::Custom);
            m_pdfView->setZoomFactor(zoom);
        }
    }
#endif
}

bool AssetBrowser::eventFilter(QObject* watched, QEvent* event)
{
    // A PDF zooms as a picture does: Cmd/Ctrl with the wheel, or a pinch.
    if (m_pdfView && watched == m_pdfView->viewport()) {
        if (event->type() == QEvent::Wheel) {
            const auto* wheel = static_cast<QWheelEvent*>(event);
            if (wheel->modifiers() & Qt::ControlModifier) {
                zoomBy(std::pow(1.0015, wheel->angleDelta().y()));
                return true;
            }
        } else if (event->type() == QEvent::NativeGesture) {
            const auto* gesture = static_cast<QNativeGestureEvent*>(event);
            if (gesture->gestureType() == Qt::ZoomNativeGesture) {
                zoomBy(1.0 + gesture->value());
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void AssetBrowser::stop()
{
    if (m_player) {
        m_player->stop();
    }
}

AssetPicker::AssetPicker(const model::Game* game, std::vector<AssetType> types,
                         const QString& title, const QString& fileFilter, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    setObjectName(QStringLiteral("assetPicker"));
    resize(860, 560);
    auto* layout = new QVBoxLayout(this);
    m_browser = new AssetBrowser(game, std::move(types), this);
    layout->addWidget(m_browser, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Use"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    auto* fromFile = buttons->addButton(tr("From a File..."), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    connect(m_browser, &AssetBrowser::currentChanged, this, [this, buttons] {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(m_browser->current().has_value());
    });
    connect(m_browser, &AssetBrowser::activated, this, [this](const LibraryEntry& entry) {
        m_entry = entry;
        accept();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        m_entry = m_browser->current();
        if (m_entry) {
            accept();
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(fromFile, &QPushButton::clicked, this, [this, title, fileFilter] {
        const QString file = QFileDialog::getOpenFileName(this, title, QString(), fileFilter);
        if (!file.isEmpty()) {
            m_file = io::pathFromUtf8(toUtf8(file));
            accept();
        }
    });
}

AssetPicker::Choice AssetPicker::choose(const model::Game* game, std::vector<AssetType> types,
                                        const QString& title, const QString& fileFilter,
                                        QWidget* parent)
{
    AssetPicker picker(game, std::move(types), title, fileFilter, parent);
    if (picker.exec() != QDialog::Accepted) {
        return {};
    }
    return {picker.entry(), picker.file()};
}

} // namespace ppucconfig::app
