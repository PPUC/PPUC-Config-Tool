#include "PlayfieldPage.h"

#include <QComboBox>
#include <QContextMenuEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "AssetBrowser.h"
#include "ComponentEditor.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "VpxTableImport.h"
#include "model/Schema.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "vpx/TableImport.h"

namespace ppucconfig::app {

using model::Asset;
using model::Component;
using model::ComponentKind;
using value::Value;

namespace {

constexpr int kIdRole = Qt::UserRole + 1;
const std::string kLocations = std::string(model::kProjectMediaFolder) + "locations/";

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

std::string lowerCase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool isPicture(const std::string& path)
{
    if (vpx::isPlayfieldPicture(path)) {
        return true;
    }
    if (!model::isProjectMedia(path)) {
        return false;
    }
    const std::string lower = lowerCase(path);
    for (const std::string extension : {".png", ".jpg", ".jpeg", ".bmp", ".webp", ".gif"}) {
        if (lower.size() > extension.size() &&
            lower.compare(lower.size() - extension.size(), extension.size(), extension) == 0) {
            return true;
        }
    }
    return false;
}

std::optional<QPointF> positionOf(const Component& component)
{
    const Value* position = component.fields.find("playfield");
    if (!position || !position->isMap()) {
        return std::nullopt;
    }
    const std::optional<double> x = position->find("x") ? position->find("x")->toDouble() : std::nullopt;
    const std::optional<double> y = position->find("y") ? position->find("y")->toDouble() : std::nullopt;
    if (!x || !y) {
        return std::nullopt;
    }
    return QPointF(*x, *y);
}

// The page's choices for this session, kept across the form being rebuilt.
PlayfieldPage::Show& lastShow()
{
    static PlayfieldPage::Show show = PlayfieldPage::Show::Switches;
    return show;
}

std::string& lastPicture()
{
    static std::string picture;
    return picture;
}

} // namespace

PlayfieldCanvas::PlayfieldCanvas(QWidget* parent)
    : ZoomPicture(parent)
{
    setObjectName(QStringLiteral("playfieldCanvas"));
    setMinimumSize(240, 320);
    setEmptyText(tr("No picture of the playfield yet: add one (a location page of the "
                    "manual, a photograph). Positions are kept without one."));
}

void PlayfieldCanvas::setDots(std::vector<Dot> dots)
{
    m_dots = std::move(dots);
    update();
}

void PlayfieldCanvas::setSelected(const std::string& id)
{
    m_selected = id;
    update();
}

int PlayfieldCanvas::dotAt(const QPointF& point) const
{
    for (int i = static_cast<int>(m_dots.size()) - 1; i >= 0; --i) {
        const QPointF centre = toWidget(m_dots[static_cast<std::size_t>(i)].x,
                                        m_dots[static_cast<std::size_t>(i)].y);
        if (std::hypot(point.x() - centre.x(), point.y() - centre.y()) <= 9) {
            return i;
        }
    }
    return -1;
}

void PlayfieldCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    paintPicture(painter);
    QFont font = painter.font();
    font.setPixelSize(10);
    font.setBold(true);
    painter.setFont(font);
    for (const Dot& dot : m_dots) {
        const QPointF centre = toWidget(dot.x, dot.y);
        const bool selected = dot.id == m_selected;
        painter.setPen(QPen(Qt::black, 1.5));
        painter.setBrush(selected ? QColor(0xff, 0x40, 0x40) : QColor(0xff, 0xb0, 0x20));
        painter.drawEllipse(centre, selected ? 8.0 : 6.0, selected ? 8.0 : 6.0);
        const QRectF labelRect(centre.x() + 8, centre.y() - 8, 120, 16);
        painter.setPen(Qt::black);
        painter.drawText(labelRect.translated(1, 1), Qt::AlignLeft | Qt::AlignVCenter, dot.label);
        painter.setPen(Qt::white);
        painter.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter, dot.label);
    }
}

void PlayfieldCanvas::mousePressEvent(QMouseEvent* event)
{
    if (panPress(event)) {
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }
    m_dragging = dotAt(event->position());
    m_moved = false;
    if (m_dragging >= 0) {
        Q_EMIT dotSelected(m_dots[static_cast<std::size_t>(m_dragging)].id);
    } else if (pictureRect().contains(event->position())) {
        const QPointF at = toPicture(event->position());
        Q_EMIT placeRequested(at.x(), at.y());
    }
}

void PlayfieldCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (panMove(event)) {
        return;
    }
    if (m_dragging < 0 || m_dragging >= static_cast<int>(m_dots.size())) {
        return;
    }
    const QPointF at = toPicture(event->position());
    m_dots[static_cast<std::size_t>(m_dragging)].x = at.x();
    m_dots[static_cast<std::size_t>(m_dragging)].y = at.y();
    m_moved = true;
    update();
}

void PlayfieldCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (panRelease(event)) {
        return;
    }
    if (m_dragging >= 0 && m_moved) {
        const Dot& dot = m_dots[static_cast<std::size_t>(m_dragging)];
        Q_EMIT dotMoved(dot.id, dot.x, dot.y);
    }
    m_dragging = -1;
    m_moved = false;
}

void PlayfieldCanvas::mouseDoubleClickEvent(QMouseEvent* event)
{
    const int index = dotAt(event->position());
    if (index >= 0) {
        Q_EMIT openRequested(m_dots[static_cast<std::size_t>(index)].id);
    }
}

void PlayfieldCanvas::contextMenuEvent(QContextMenuEvent* event)
{
    const int index = dotAt(event->pos());
    if (index < 0) {
        return;
    }
    const std::string id = m_dots[static_cast<std::size_t>(index)].id;
    QMenu menu(this);
    menu.addAction(tr("Open in Form"), this, [this, id] { Q_EMIT openRequested(id); });
    menu.addAction(tr("Take Off the Playfield"), this, [this, id] { Q_EMIT removeRequested(id); });
    menu.exec(event->globalPos());
}

PlayfieldPage::PlayfieldPage(const model::Game* game, std::function<void(edit::Command)> handler,
                             QWidget* parent, std::string variantId)
    : QWidget(parent)
    , m_game(game)
    , m_handler(std::move(handler))
    , m_show(lastShow())
    , m_variant(std::move(variantId))
    , m_pictureBox(new QComboBox(this))
    , m_showBox(new QComboBox(this))
    , m_devices(new QListWidget(this))
    , m_canvas(new PlayfieldCanvas(this))
{
    setObjectName(QStringLiteral("playfieldPage"));
    m_canvas->setAlignLeft(true);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* note = new QLabel(tr("Where the devices are on the playfield, for the switch test, the "
                               "slides and finding a part. Choose a device on the left and click "
                               "the picture to place it; drag a dot to move it, double-click it "
                               "to open the device, right-click it to take it off."),
                            this);
    note->setWordWrap(true);
    note->setEnabled(false);
    layout->addWidget(note);

    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Show"), this));
    m_showBox->setObjectName(QStringLiteral("playfieldShow"));
    m_showBox->addItem(tr("Switches"), static_cast<int>(Show::Switches));
    m_showBox->addItem(tr("Lamps and flashers"), static_cast<int>(Show::Lamps));
    m_showBox->addItem(tr("Coils and motors"), static_cast<int>(Show::Coils));
    m_showBox->addItem(tr("Everything"), static_cast<int>(Show::All));
    m_showBox->setCurrentIndex(m_showBox->findData(static_cast<int>(m_show)));
    connect(m_showBox, &QComboBox::activated, this,
            [this](int) { setShow(static_cast<Show>(m_showBox->currentData().toInt())); });
    row->addWidget(m_showBox);
    row->addSpacing(12);
    row->addWidget(new QLabel(tr("Picture"), this));
    m_pictureBox->setObjectName(QStringLiteral("playfieldPicture"));
    connect(m_pictureBox, &QComboBox::activated, this,
            [this](int) {
                m_chosen = toUtf8(m_pictureBox->currentData().toString());
                usePicture(m_chosen);
            });
    m_pictureBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_pictureBox->setMinimumContentsLength(16);
    row->addWidget(m_pictureBox, 1);
    layout->addLayout(row);
    // The buttons and the zoom in a row of their own, so that the page fits a narrow window.
    row = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add Picture..."), this);
    connect(add, &QPushButton::clicked, this, [this] {
        const AssetPicker::Choice choice = AssetPicker::choose(
            m_game, {runtime::AssetType::Image}, tr("Add Playfield Picture"),
            tr("Images (*.png *.jpg *.jpeg *.bmp *.webp);;All files (*)"), this);
        if (choice.entry) {
            addPicture(*choice.entry);
        } else if (choice.file) {
            addPicture(*choice.file);
        }
    });
    row->addWidget(add);
    auto* fromTable = new QPushButton(tr("From VPX Table..."), this);
    fromTable->setObjectName(QStringLiteral("playfieldFromVpx"));
    fromTable->setToolTip(tr("The playfield picture and where the switches, lamps, flashers and "
                             "coils are, from a finished Visual Pinball X table."));
    connect(fromTable, &QPushButton::clicked, this, [this] {
        importVpxTable(
            m_game,
            [this](edit::Command command) {
                // The picture taken is the one shown when the page is built again.
                for (const edit::AssetChange& change : command.assets) {
                    if (vpx::isPlayfieldPicture(change.path)) {
                        lastPicture() = change.path;
                    }
                }
                emitEdit(std::move(command));
            },
            this, m_variant);
    });
    row->addWidget(fromTable);
    auto* corners = new QPushButton(tr("Set Corners..."), this);
    corners->setObjectName(QStringLiteral("playfieldCorners"));
    corners->setToolTip(tr("Click the four corners of the playfield on the picture, so that "
                           "positions are drawn where they are on a scan of a manual page."));
    connect(corners, &QPushButton::clicked, this, &PlayfieldPage::startSettingCorners);
    row->addWidget(corners);
    row->addStretch(1);
    // Zoom, for reading a scanned page.
    auto* zoom = new ZoomBar(this);
    zoom->setObjectName(QStringLiteral("playfieldZoom"));
    connect(zoom, &ZoomBar::zoomRequested, this, [this](double factor) {
        m_canvas->setZoom(factor > 0 ? m_canvas->zoom() * factor : 1.0);
    });
    connect(m_canvas, &ZoomPicture::zoomChanged, zoom, &ZoomBar::setZoom);
    row->addWidget(zoom);
    layout->addLayout(row);
    m_cornerNote = new QLabel(this);
    m_cornerNote->setObjectName(QStringLiteral("playfieldCornerNote"));
    m_cornerNote->setWordWrap(true);
    layout->addWidget(m_cornerNote);

    auto* splitter = new QSplitter(this);
    m_devices->setObjectName(QStringLiteral("playfieldDevices"));
    splitter->addWidget(m_devices);
    splitter->addWidget(m_canvas);
    splitter->setStretchFactor(1, 3);
    layout->addWidget(splitter, 1);
    setMinimumHeight(520);

    connect(m_devices, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem* item, QListWidgetItem*) {
                m_canvas->setSelected(item ? toUtf8(item->data(kIdRole).toString()) : std::string());
            });
    connect(m_devices, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        Q_EMIT openRequested(toUtf8(item->data(kIdRole).toString()));
    });
    connect(m_canvas, &PlayfieldCanvas::dotSelected, this, &PlayfieldPage::selectDevice);
    connect(m_canvas, &PlayfieldCanvas::dotMoved, this,
            [this](const std::string& id, double x, double y) { place(id, QPointF(x, y)); });
    connect(m_canvas, &PlayfieldCanvas::placeRequested, this, [this](double x, double y) {
        if (settingCorners()) {
            cornerClicked(x, y);
            return;
        }
        const std::string id = selectedDevice();
        if (!id.empty()) {
            place(id, QPointF(x, y));
            // On to the next device not placed yet, for placing them one after the other.
            for (int i = m_devices->currentRow() + 1; i < m_devices->count(); ++i) {
                const std::string next = toUtf8(m_devices->item(i)->data(kIdRole).toString());
                if (!m_positions[next]) {
                    m_devices->setCurrentRow(i);
                    break;
                }
            }
        }
    });
    connect(m_canvas, &PlayfieldCanvas::openRequested, this, &PlayfieldPage::openRequested);
    connect(m_canvas, &PlayfieldCanvas::removeRequested, this,
            [this](const std::string& id) { place(id, std::nullopt); });

    for (const Component& component : m_game->components()) {
        m_positions[component.id] = positionOf(component);
    }
    for (const std::string& path : pictures()) {
        m_pictureBox->addItem(pictureLabel(path), fromUtf8(path));
    }
    fill();
}

std::string PlayfieldPage::ownPicture() const
{
    return m_variant.empty() ? std::string()
                             : runtime::variantFilesPrefix(m_variant) + runtime::kPlayfieldPicture;
}

QString PlayfieldPage::pictureLabel(const std::string& path) const
{
    if (path == runtime::kPlayfieldPicture) {
        return tr("Playfield (the machine's)");
    }
    if (vpx::isPlayfieldPicture(path)) {
        const std::string prefix = runtime::kVariantFilesFolder;
        const std::string id = path.substr(prefix.size(), path.find('/', prefix.size()) - prefix.size());
        const Component* variant = m_game->find(id);
        std::string name = variant ? model::textField(variant->fields, "title") : std::string();
        if (name.empty() && variant) {
            if (const Value* rom = model::fieldAt(variant->fields, "ini.Game.Rom")) {
                name = rom->text();
            }
        }
        return tr("Playfield (the variant %1)").arg(fromUtf8(name.empty() ? id : name));
    }
    return fromUtf8(path.substr(std::string(model::kProjectMediaFolder).size()));
}

std::vector<std::string> PlayfieldPage::pictures() const
{
    std::vector<std::string> paths;
    for (const Asset& asset : m_game->assets()) {
        // Another variant's playfield is not this one's.
        if (isPicture(asset.path) &&
            !(vpx::isPlayfieldPicture(asset.path) && asset.path != runtime::kPlayfieldPicture &&
              (m_variant.empty() || asset.path != ownPicture()))) {
            paths.push_back(asset.path);
        }
    }
    // The playfield pictures first: the variant's own, the machine's.
    std::sort(paths.begin(), paths.end(), [](const std::string& a, const std::string& b) {
        const int ra = a == runtime::kPlayfieldPicture ? 1 : vpx::isPlayfieldPicture(a) ? 0 : 2;
        const int rb = b == runtime::kPlayfieldPicture ? 1 : vpx::isPlayfieldPicture(b) ? 0 : 2;
        return ra != rb ? ra < rb : a < b;
    });
    return paths;
}

bool PlayfieldPage::shows(const Component& component) const
{
    const std::string type = model::textField(component.fields, "type");
    const std::string role = model::textField(component.fields, "ledRole");
    const bool isSwitch =
        component.kind == ComponentKind::Switch || component.kind == ComponentKind::MatrixSwitch;
    const bool isLamp = component.kind == ComponentKind::MatrixLamp ||
                        (component.kind == ComponentKind::Led && role != "gi" && role != "segment") ||
                        (component.kind == ComponentKind::Output &&
                         (type == "lamp" || type == "flasher"));
    const bool isCoil = component.kind == ComponentKind::Output && !isLamp;
    switch (m_show) {
    case Show::Switches:
        return isSwitch;
    case Show::Lamps:
        return isLamp;
    case Show::Coils:
        return isCoil;
    case Show::All:
        return isSwitch || isLamp || isCoil;
    }
    return false;
}

void PlayfieldPage::setShow(Show show)
{
    m_show = show;
    lastShow() = show;
    m_showBox->setCurrentIndex(m_showBox->findData(static_cast<int>(show)));
    fill();
}

void PlayfieldPage::usePicture(const std::string& path)
{
    m_picture = path;
    lastPicture() = path;
    m_pictureBox->setCurrentIndex(std::max(0, m_pictureBox->findData(fromUtf8(path))));
    QPixmap pixmap;
    const auto asset = std::find_if(m_game->assets().begin(), m_game->assets().end(),
                                    [&](const Asset& a) { return a.path == path; });
    if (asset != m_game->assets().end()) {
        if (const std::optional<std::string> bytes = project::readAsset(*asset)) {
            pixmap.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                static_cast<uint>(bytes->size()));
        }
    }
    m_canvas->setPicture(pixmap);
    const std::optional<wizard::Corners> corners =
        path.empty() ? std::nullopt : wizard::locationCorners(*m_game, path);
    m_hasCorners = corners.has_value();
    m_corners = corners.value_or(wizard::uprightCorners());
    updateCornerNote();
}

void PlayfieldPage::fill()
{
    // The picture for what is shown: the one chosen on this page, else the variant's own
    // playfield, else a playfield picture taken last, else the machine's, else the location page
    // of its kind, else the one chosen last.
    const std::vector<std::string> paths = pictures();
    auto has = [&](const std::string& path) {
        return !path.empty() && std::find(paths.begin(), paths.end(), path) != paths.end();
    };
    const char* wanted = m_show == Show::Lamps ? "lamps" : m_show == Show::Coils ? "solenoids"
                                                                                 : "switches";
    std::string picture;
    if (has(m_chosen)) {
        picture = m_chosen;
    } else if (!m_variant.empty() && has(ownPicture())) {
        picture = ownPicture();
    } else if (vpx::isPlayfieldPicture(lastPicture()) && has(lastPicture())) {
        picture = lastPicture();
    } else if (std::find(paths.begin(), paths.end(), runtime::kPlayfieldPicture) != paths.end()) {
        picture = runtime::kPlayfieldPicture;
    }
    for (const std::string& path : paths) {
        if (picture.empty() && path.rfind(kLocations + wanted + ".", 0) == 0) {
            picture = path;
        }
    }
    if (picture.empty() && std::find(paths.begin(), paths.end(), lastPicture()) != paths.end()) {
        picture = lastPicture();
    }
    if (picture.empty() && !paths.empty()) {
        picture = paths.front();
    }
    usePicture(picture);

    const std::string selected = selectedDevice();
    m_devices->clear();
    std::vector<PlayfieldCanvas::Dot> dots;
    int placed = 0;
    for (const Component& component : m_game->components()) {
        if (!shows(component)) {
            continue;
        }
        const std::optional<QPointF>& position = m_positions[component.id];
        auto* item = new QListWidgetItem(ComponentEditor::componentLabel(component), m_devices);
        item->setData(kIdRole, fromUtf8(component.id));
        if (position) {
            ++placed;
            const wizard::Point onPicture =
                wizard::playfieldToImage(m_corners, {position->x(), position->y()});
            dots.push_back({component.id,
                            QString::number(model::intField(component.fields, "number")),
                            onPicture.x, onPicture.y});
        } else {
            item->setForeground(QColor(0x90, 0x90, 0x90));
            item->setToolTip(tr("Not placed yet"));
        }
        if (component.id == selected) {
            m_devices->setCurrentItem(item);
        }
    }
    m_canvas->setDots(std::move(dots));
    m_devices->setToolTip(tr("%1 of %2 placed").arg(placed).arg(m_devices->count()));
}

std::string PlayfieldPage::selectedDevice() const
{
    const QListWidgetItem* item = m_devices->currentItem();
    return item ? toUtf8(item->data(kIdRole).toString()) : std::string();
}

void PlayfieldPage::selectDevice(const std::string& id)
{
    for (int i = 0; i < m_devices->count(); ++i) {
        if (toUtf8(m_devices->item(i)->data(kIdRole).toString()) == id) {
            m_devices->setCurrentRow(i);
            return;
        }
    }
}

void PlayfieldPage::place(const std::string& id, std::optional<QPointF> position)
{
    std::optional<Value> value;
    if (position) {
        const std::optional<wizard::Point> playfield =
            wizard::imageToPlayfield(m_corners, {position->x(), position->y()});
        if (!playfield) {
            return;
        }
        // Off the outline is the nearest edge of the playfield.
        const wizard::Point clamped{std::clamp(playfield->x, 0.0, 1.0),
                                    std::clamp(playfield->y, 0.0, 1.0)};
        value = wizard::positionToValue(clamped);
        // As stored: rounded to four places.
        position = QPointF(value->find("x")->toDouble().value_or(0),
                           value->find("y")->toDouble().value_or(0));
    }
    m_positions[id] = position;
    const std::string current = selectedDevice();
    edit::Command command = edit::setField(*m_game, id, "playfield", std::move(value));
    // Each placing its own step: not merged as typing into a field is. Still a field's edit, so
    // the page is not built again for it.
    static int placing = 0;
    command.mergeKey = id + "/playfield/" + std::to_string(++placing);
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Place %1"),
                                   model::kindNoun(m_game->find(id)->kind)));
    emitEdit(std::move(command));
    fill();
    selectDevice(current.empty() ? id : current);
}

void PlayfieldPage::startSettingCorners()
{
    if (m_picture.empty()) {
        return;
    }
    m_cornerStep = 0;
    updateCornerNote();
}

void PlayfieldPage::cornerClicked(double x, double y)
{
    wizard::Point* corners[] = {&m_newCorners.flipperLeft, &m_newCorners.flipperRight,
                                &m_newCorners.farRight, &m_newCorners.farLeft};
    *corners[m_cornerStep] = {x, y};
    if (++m_cornerStep < 4) {
        updateCornerNote();
        return;
    }
    m_cornerStep = -1;
    if (!wizard::imageToPlayfield(m_newCorners, {0.5, 0.5})) {
        updateCornerNote();
        return;
    }
    // Keyed by the picture's name under locations/ (switches, lamps, solenoids, or its own).
    const std::string name = io::utf8FromPath(io::pathFromUtf8(m_picture).stem());
    emitEdit(edit::setField(*m_game, m_game->game().id,
                            std::string(wizard::kGameLocationCorners) + "." + name,
                            wizard::cornersToValue(m_newCorners)));
}

void PlayfieldPage::updateCornerNote()
{
    static const char* const steps[] = {
        QT_TR_NOOP("Click the playfield's corner beside the left flipper."),
        QT_TR_NOOP("Click the playfield's corner beside the right flipper."),
        QT_TR_NOOP("Click the playfield's far right corner, at the top arch."),
        QT_TR_NOOP("Click the playfield's far left corner, at the top arch."),
    };
    if (m_cornerStep >= 0) {
        m_cornerNote->setText(tr(steps[m_cornerStep]));
        m_cornerNote->setStyleSheet(QStringLiteral("font-weight: bold;"));
    } else if (!m_picture.empty() && !m_hasCorners && !vpx::isPlayfieldPicture(m_picture)) {
        m_cornerNote->setText(tr("This picture has no playfield corners: it is taken for the "
                                 "playfield itself, flippers at the bottom. For a manual page "
                                 "with margins or a sideways scan, use Set Corners."));
        m_cornerNote->setStyleSheet(QString());
    } else {
        m_cornerNote->clear();
    }
    m_cornerNote->setVisible(!m_cornerNote->text().isEmpty());
}

bool PlayfieldPage::addPicture(const std::filesystem::path& file)
{
    std::optional<std::string> bytes = io::readTextFile(file);
    if (!bytes) {
        auto* box = new QMessageBox(QMessageBox::Warning, tr("Cannot Read"),
                                    tr("%1 cannot be read.").arg(fromUtf8(io::utf8FromPath(file))),
                                    QMessageBox::Ok, this);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
        return false;
    }
    std::string name = io::utf8FromPath(file.filename());
    std::replace(name.begin(), name.end(), '/', '_');
    const std::string path = kLocations + name;
    Asset asset;
    asset.bytes = std::make_shared<const std::string>(std::move(*bytes));
    lastPicture() = path;
    emitEdit(edit::setAsset(*m_game, path, std::move(asset)));
    return true;
}

bool PlayfieldPage::addPicture(const runtime::LibraryEntry& entry)
{
    if (entry.role == runtime::AssetRole::ProjectPicture) {
        usePicture(entry.place);
        return true;
    }
    std::string name = entry.name;
    std::replace(name.begin(), name.end(), '/', '_');
    const std::string path = kLocations + name;
    std::vector<Asset> placed = runtime::placedAt(*m_game, entry, path);
    if (placed.empty()) {
        return false;
    }
    lastPicture() = path;
    emitEdit(edit::setAsset(*m_game, path, std::move(placed.front())));
    return true;
}

void PlayfieldPage::emitEdit(edit::Command command)
{
    if (m_handler && !command.isEmpty()) {
        m_handler(std::move(command));
    }
}

} // namespace ppucconfig::app
