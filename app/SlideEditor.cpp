#include "SlideEditor.h"

#include <QComboBox>
#include <QContextMenuEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <set>

#include "AssetBrowser.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"

namespace ppucconfig::app {

using model::Asset;
using model::Component;
using value::Value;

namespace {

const std::string kSlidesPrefix = std::string(runtime::kSlidesFolder) + "/";
// The eight sides an arrow comes in from, as ppuc and config-tool know them.
const char* const kPointers[] = {"left",       "right",      "above",      "below",
                                 "above-left", "above-right", "below-left", "below-right"};

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

// A coordinate as config-tool writes it: four places, no trailing zeros.
Value coordinate(double value)
{
    value = std::clamp(value, 0.0, 1.0);
    QString text = QString::number(value, 'f', 4);
    while (text.endsWith(QLatin1Char('0'))) {
        text.chop(1);
    }
    if (text.endsWith(QLatin1Char('.'))) {
        text.chop(1);
    }
    return Value::plain(toUtf8(text));
}

double numberOf(const Value& marker, const char* key, double fallback = 0)
{
    const Value* value = marker.find(key);
    return value ? value->toDouble().value_or(fallback) : fallback;
}

bool isPicture(const std::string& path)
{
    if (path.rfind(kSlidesPrefix, 0) != 0 || path.find('/', kSlidesPrefix.size()) != std::string::npos) {
        return false;
    }
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const char* extension : {".png", ".jpg", ".jpeg", ".bmp", ".webp", ".gif"}) {
        const std::string e = extension;
        if (lower.size() > e.size() && lower.compare(lower.size() - e.size(), e.size(), e) == 0) {
            return true;
        }
    }
    return false;
}

// The unit vector an arrow from the side comes in along.
QPointF pointerDirection(const std::string& pointer)
{
    const double d = std::sqrt(0.5);
    if (pointer == "right") return {-1, 0};
    if (pointer == "above") return {0, 1};
    if (pointer == "below") return {0, -1};
    if (pointer == "above-left") return {d, d};
    if (pointer == "above-right") return {-d, d};
    if (pointer == "below-left") return {d, -d};
    if (pointer == "below-right") return {-d, -d};
    return {1, 0};
}

void drawArrow(QPainter& painter, const QPointF& from, const QPointF& to, double headSize)
{
    painter.drawLine(from, to);
    const QPointF direction = to - from;
    const double length = std::hypot(direction.x(), direction.y());
    if (length < 1) {
        return;
    }
    const QPointF unit = direction / length;
    const QPointF normal(-unit.y(), unit.x());
    QPainterPath head;
    head.moveTo(to);
    head.lineTo(to - unit * headSize + normal * headSize * 0.5);
    head.lineTo(to - unit * headSize - normal * headSize * 0.5);
    head.closeSubpath();
    painter.fillPath(head, painter.pen().color());
}

} // namespace

SlideCanvas::SlideCanvas(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("slideCanvas"));
    setMinimumHeight(240);
    setMouseTracking(false);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void SlideCanvas::setPicture(const QPixmap& picture)
{
    m_picture = picture;
    update();
}

void SlideCanvas::setMarkers(Value markers)
{
    m_markers = markers.isList() ? std::move(markers) : Value::list();
    update();
}

QRectF SlideCanvas::pictureRect() const
{
    const QRectF area = QRectF(rect()).adjusted(4, 4, -4, -4);
    const QSizeF size = m_picture.isNull() ? QSizeF(4, 3) : QSizeF(m_picture.size());
    const QSizeF fitted = size.scaled(area.size(), Qt::KeepAspectRatio);
    return {area.center().x() - fitted.width() / 2, area.center().y() - fitted.height() / 2,
            fitted.width(), fitted.height()};
}

QPointF SlideCanvas::toWidget(double x, double y) const
{
    const QRectF picture = pictureRect();
    return {picture.left() + x * picture.width(), picture.top() + y * picture.height()};
}

QPointF SlideCanvas::toPicture(const QPointF& point) const
{
    const QRectF picture = pictureRect();
    return {std::clamp((point.x() - picture.left()) / picture.width(), 0.0, 1.0),
            std::clamp((point.y() - picture.top()) / picture.height(), 0.0, 1.0)};
}

int SlideCanvas::markerAt(const QPointF& point) const
{
    const double radius = std::max(10.0, pictureRect().height() * 0.035);
    for (int i = static_cast<int>(m_markers.items().size()) - 1; i >= 0; --i) {
        const Value& marker = m_markers.items()[static_cast<std::size_t>(i)];
        const QPointF centre = toWidget(numberOf(marker, "x"), numberOf(marker, "y"));
        if (std::hypot(point.x() - centre.x(), point.y() - centre.y()) <= radius) {
            return i;
        }
    }
    return -1;
}

double SlideCanvas::handleRadius() const
{
    return std::max(5.0, pictureRect().height() * 0.012);
}

QPointF SlideCanvas::arrowStart(const Value& marker) const
{
    const QPointF centre = toWidget(numberOf(marker, "x"), numberOf(marker, "y"));
    if (marker.find("fromX") && marker.find("fromY")) {
        return toWidget(numberOf(marker, "fromX"), numberOf(marker, "fromY"));
    }
    const double radius = std::max(10.0, pictureRect().height() * 0.035);
    return centre - pointerDirection(model::textField(marker, "pointer")) * radius * 4;
}

int SlideCanvas::arrowStartAt(const QPointF& point) const
{
    const double reach = handleRadius() + 4;
    for (int i = static_cast<int>(m_markers.items().size()) - 1; i >= 0; --i) {
        const QPointF start = arrowStart(m_markers.items()[static_cast<std::size_t>(i)]);
        if (std::hypot(point.x() - start.x(), point.y() - start.y()) <= reach) {
            return i;
        }
    }
    return -1;
}

void SlideCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(0x20, 0x20, 0x20));
    const QRectF picture = pictureRect();
    if (m_picture.isNull()) {
        painter.setPen(QColor(0xa0, 0xa0, 0xa0));
        painter.drawRect(picture);
        painter.drawText(picture, Qt::AlignCenter, tr("No picture: a slide of words only"));
    } else {
        painter.drawPixmap(picture, m_picture, QRectF(m_picture.rect()));
    }
    // As ppuc draws them: amber, a ring, the number in it, an arrow to the ring.
    const QColor amber(0xff, 0xb0, 0x20);
    const double radius = std::max(10.0, picture.height() * 0.035);
    for (const Value& marker : m_markers.items()) {
        const QPointF centre = toWidget(numberOf(marker, "x"), numberOf(marker, "y"));
        painter.setPen(QPen(amber, std::max(2.0, radius / 4)));
        const QPointF from = arrowStart(marker);
        const QPointF towards = centre - from;
        const double length = std::hypot(towards.x(), towards.y());
        if (length > radius) {
            drawArrow(painter, from, centre - towards / length * radius, radius * 0.8);
        }
        // The grip at the arrow's start: drag it for the arrow's direction and length.
        painter.save();
        painter.setPen(QPen(Qt::white, 1.5));
        painter.setBrush(amber);
        painter.drawEllipse(from, handleRadius(), handleRadius());
        painter.restore();
        painter.setBrush(QColor(0, 0, 0, 160));
        painter.drawEllipse(centre, radius, radius);
        painter.setBrush(Qt::NoBrush);
        if (const Value* number = marker.find("number"); number && number->toInteger()) {
            QFont font = painter.font();
            font.setBold(true);
            font.setPixelSize(static_cast<int>(radius * 1.2));
            painter.setFont(font);
            painter.drawText(QRectF(centre.x() - radius, centre.y() - radius, radius * 2, radius * 2),
                             Qt::AlignCenter, QString::number(*number->toInteger()));
        }
    }
}

void SlideCanvas::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }
    // The grip at an arrow's start first: it may lie on top of another marker.
    const int start = arrowStartAt(event->position());
    m_dragging = start >= 0 ? start : markerAt(event->position());
    m_draggingArrow =
        start >= 0 || (m_dragging >= 0 && (event->modifiers() & Qt::AltModifier));
    m_moved = false;
    if (m_dragging < 0 && pictureRect().contains(event->position())) {
        const QPointF at = toPicture(event->position());
        addMarker(at.x(), at.y());
    }
}

void SlideCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragging < 0 || m_dragging >= static_cast<int>(m_markers.items().size())) {
        return;
    }
    const QPointF at = toPicture(event->position());
    Value& marker = m_markers.items()[static_cast<std::size_t>(m_dragging)];
    if (m_draggingArrow) {
        marker.set("fromX", coordinate(at.x()));
        marker.set("fromY", coordinate(at.y()));
        marker.remove("pointer");
    } else {
        marker.set("x", coordinate(at.x()));
        marker.set("y", coordinate(at.y()));
    }
    m_moved = true;
    update();
}

void SlideCanvas::mouseReleaseEvent(QMouseEvent*)
{
    if (m_dragging >= 0 && m_moved) {
        edited();
    }
    m_dragging = -1;
    m_moved = false;
}

void SlideCanvas::contextMenuEvent(QContextMenuEvent* event)
{
    const int index = markerAt(event->pos());
    if (index < 0) {
        return;
    }
    const Value& marker = m_markers.items()[static_cast<std::size_t>(index)];
    QMenu menu(this);
    menu.addAction(tr("Number..."), this, [this, index, &marker] {
        bool ok = false;
        const int current = static_cast<int>(model::intField(marker, "number"));
        const int number = QInputDialog::getInt(this, tr("Marker"), tr("Number (0: none):"),
                                                current, 0, 99, 1, &ok);
        if (ok) {
            setNumber(index, number > 0 ? std::optional<int>(number) : std::nullopt);
        }
    });
    QMenu* side = menu.addMenu(tr("Arrow From"));
    const std::string currentPointer = model::textField(marker, "pointer");
    const bool hasStart = marker.find("fromX") != nullptr;
    QAction* none = side->addAction(tr("Default (left)"), this,
                                    [this, index] { setPointer(index, {}); });
    none->setCheckable(true);
    none->setChecked(currentPointer.empty() && !hasStart);
    for (const char* pointer : kPointers) {
        QAction* action = side->addAction(QString::fromLatin1(pointer), this, [this, index, pointer] {
            setPointer(index, QString::fromLatin1(pointer));
        });
        action->setCheckable(true);
        action->setChecked(currentPointer == pointer && !hasStart);
    }
    if (hasStart) {
        menu.addAction(tr("Remove Arrow Start"), this,
                       [this, index] { setArrowStart(index, std::nullopt); });
    }
    menu.addSeparator();
    menu.addAction(tr("Delete Marker"), this, [this, index] { removeMarker(index); });
    menu.exec(event->globalPos());
}

void SlideCanvas::addMarker(double x, double y)
{
    int64_t next = 1;
    for (const Value& marker : m_markers.items()) {
        next = std::max(next, model::intField(marker, "number") + 1);
    }
    Value marker = Value::map();
    marker.set("x", coordinate(x));
    marker.set("y", coordinate(y));
    marker.set("number", Value::integer(next));
    m_markers.push(std::move(marker));
    edited();
}

void SlideCanvas::moveMarker(int index, double x, double y)
{
    if (index < 0 || index >= static_cast<int>(m_markers.items().size())) {
        return;
    }
    Value& marker = m_markers.items()[static_cast<std::size_t>(index)];
    marker.set("x", coordinate(x));
    marker.set("y", coordinate(y));
    edited();
}

void SlideCanvas::setArrowStart(int index, std::optional<QPointF> start)
{
    if (index < 0 || index >= static_cast<int>(m_markers.items().size())) {
        return;
    }
    Value& marker = m_markers.items()[static_cast<std::size_t>(index)];
    if (start) {
        marker.set("fromX", coordinate(start->x()));
        marker.set("fromY", coordinate(start->y()));
    } else {
        marker.remove("fromX");
        marker.remove("fromY");
    }
    edited();
}

void SlideCanvas::setNumber(int index, std::optional<int> number)
{
    if (index < 0 || index >= static_cast<int>(m_markers.items().size())) {
        return;
    }
    Value& marker = m_markers.items()[static_cast<std::size_t>(index)];
    if (number) {
        marker.set("number", Value::integer(*number));
    } else {
        marker.remove("number");
    }
    edited();
}

void SlideCanvas::setPointer(int index, const QString& pointer)
{
    if (index < 0 || index >= static_cast<int>(m_markers.items().size())) {
        return;
    }
    Value& marker = m_markers.items()[static_cast<std::size_t>(index)];
    // A side replaces a drawn start: the arrow comes from one or the other.
    marker.remove("fromX");
    marker.remove("fromY");
    if (pointer.isEmpty()) {
        marker.remove("pointer");
    } else {
        marker.set("pointer", Value::string(toUtf8(pointer)));
    }
    edited();
}

void SlideCanvas::removeMarker(int index)
{
    if (index < 0 || index >= static_cast<int>(m_markers.items().size())) {
        return;
    }
    m_markers.items().erase(m_markers.items().begin() + index);
    edited();
}

void SlideCanvas::edited()
{
    update();
    Q_EMIT markersEdited(m_markers);
}

SlideEditor::SlideEditor(const model::Game* game, std::string slideId,
                         std::function<void(edit::Command)> handler, QWidget* parent)
    : QWidget(parent)
    , m_game(game)
    , m_id(std::move(slideId))
    , m_handler(std::move(handler))
    , m_pictures(new QComboBox(this))
    , m_canvas(new SlideCanvas(this))
{
    setObjectName(QStringLiteral("slideEditor"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    const Component* slide = m_game->find(m_id);
    const std::string current = slide ? model::textField(slide->fields, "image") : std::string();

    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Picture"), this));
    m_pictures->setObjectName(QStringLiteral("slidePicture"));
    m_pictures->addItem(tr("(none: words only)"), QString());
    std::set<std::string> names;
    for (const Asset& asset : m_game->assets()) {
        if (isPicture(asset.path)) {
            names.insert(asset.path.substr(kSlidesPrefix.size()));
        }
    }
    for (const std::string& name : names) {
        m_pictures->addItem(fromUtf8(name), fromUtf8(name));
    }
    if (!current.empty() && m_pictures->findData(fromUtf8(current)) < 0) {
        m_pictures->addItem(tr("%1 (not in the game)").arg(fromUtf8(current)), fromUtf8(current));
    }
    m_pictures->setCurrentIndex(std::max(0, m_pictures->findData(fromUtf8(current))));
    m_pictures->setToolTip(tr("The game's slide pictures: several slides may share one, each "
                              "with its own markers."));
    connect(m_pictures, &QComboBox::activated, this,
            [this](int) { usePicture(toUtf8(m_pictures->currentData().toString())); });
    row->addWidget(m_pictures, 1);
    auto* add = new QPushButton(tr("Add Picture..."), this);
    connect(add, &QPushButton::clicked, this, [this] {
        const AssetPicker::Choice choice = AssetPicker::choose(
            m_game, {runtime::AssetType::Image}, tr("Add Slide Picture"),
            tr("Images (*.png *.jpg *.jpeg *.bmp *.webp);;All files (*)"), this);
        if (choice.entry) {
            usePictureEntry(*choice.entry);
        } else if (choice.file) {
            usePictureFile(*choice.file);
        }
    });
    row->addWidget(add);
    layout->addLayout(row);

    if (!current.empty()) {
        const auto asset =
            std::find_if(m_game->assets().begin(), m_game->assets().end(),
                         [&](const Asset& a) { return a.path == kSlidesPrefix + current; });
        if (asset != m_game->assets().end()) {
            if (const std::optional<std::string> bytes = project::readAsset(*asset)) {
                QPixmap pixmap;
                pixmap.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                    static_cast<uint>(bytes->size()));
                m_canvas->setPicture(pixmap);
            }
        }
    }
    const Value* markers = slide ? slide->fields.find("markers") : nullptr;
    m_canvas->setMarkers(markers ? *markers : Value::list());
    connect(m_canvas, &SlideCanvas::markersEdited, this, [this](const Value& list) {
        emitEdit(edit::setField(*m_game, m_id, "markers",
                                list.items().empty() ? std::nullopt : std::optional<Value>(list)));
    });
    layout->addWidget(m_canvas, 1);
    auto* help = new QLabel(tr("Click the picture to mark a target; drag a marker to move it; "
                               "drag the dot at an arrow's start to change its direction and length. "
                               "Right-click a marker for its number, its side or to delete it."),
                            this);
    help->setWordWrap(true);
    help->setEnabled(false);
    layout->addWidget(help);
}

void SlideEditor::usePicture(const std::string& name)
{
    emitEdit(edit::setField(*m_game, m_id, "image",
                            name.empty() ? std::nullopt : std::optional<Value>(Value::string(name))));
}

bool SlideEditor::usePictureFile(const std::filesystem::path& file)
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
    // Named after the file, lower case with dashes, as config-tool names slide pictures; a
    // number when another picture has the name.
    std::string base;
    for (const char c : io::utf8FromPath(file.stem())) {
        const char lowered = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if ((lowered >= 'a' && lowered <= 'z') || (lowered >= '0' && lowered <= '9')) {
            base += lowered;
        } else if (!base.empty() && base.back() != '-') {
            base += '-';
        }
    }
    while (!base.empty() && base.back() == '-') {
        base.pop_back();
    }
    if (base.empty()) {
        base = "slide";
    }
    std::string extension = io::utf8FromPath(file.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::string name = base + extension;
    for (int suffix = 2; std::any_of(m_game->assets().begin(), m_game->assets().end(),
                                     [&](const Asset& a) { return a.path == kSlidesPrefix + name; });
         ++suffix) {
        name = base + "-" + std::to_string(suffix) + extension;
    }
    Asset asset;
    asset.bytes = std::make_shared<const std::string>(std::move(*bytes));
    emitEdit(
        edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add slide picture")),
                      {edit::setAsset(*m_game, kSlidesPrefix + name, std::move(asset)),
                       edit::setField(*m_game, m_id, "image", Value::string(name))}));
    return true;
}

bool SlideEditor::usePictureEntry(const runtime::LibraryEntry& entry)
{
    if (entry.owner.empty() && entry.role == runtime::AssetRole::SlideImage) {
        usePicture(entry.place.substr(kSlidesPrefix.size()));
        return true;
    }
    std::string name = entry.name;
    const std::size_t dot = name.rfind('.');
    const std::string base = dot == std::string::npos ? name : name.substr(0, dot);
    const std::string extension = dot == std::string::npos ? std::string() : name.substr(dot);
    for (int suffix = 2; std::any_of(m_game->assets().begin(), m_game->assets().end(),
                                     [&](const Asset& a) { return a.path == kSlidesPrefix + name; });
         ++suffix) {
        name = base + "-" + std::to_string(suffix) + extension;
    }
    std::vector<Asset> placed = runtime::placedAt(*m_game, entry, kSlidesPrefix + name);
    if (placed.empty()) {
        return false;
    }
    emitEdit(
        edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Add slide picture")),
                      {edit::setAsset(*m_game, kSlidesPrefix + name, std::move(placed.front())),
                       edit::setField(*m_game, m_id, "image", Value::string(name))}));
    return true;
}

void SlideEditor::emitEdit(edit::Command command)
{
    if (m_handler && !command.isEmpty()) {
        m_handler(std::move(command));
    }
}

} // namespace ppucconfig::app
