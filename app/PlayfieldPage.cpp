#include "PlayfieldPage.h"

#include <QComboBox>
#include <QContextMenuEvent>
#include <QCursor>
#include <QHelpEvent>
#include <QToolTip>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QCheckBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "AssetBrowser.h"
#include "ComponentEditor.h"
#include "Translations.h"
#include "io/Utf8Path.h"
#include "model/BoardHardware.h"
#include "io/Yaml.h"
#include "VpxTableImport.h"
#include "model/Lamps.h"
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

bool& lastGrid()
{
    static bool grid = true;
    return grid;
}

// The grid: ten columns, A to J from the left, and 22 rows, 1 to 22 from the top arch down, so
// that a cell is about square on a playfield 2.2 times as long as it is wide.
constexpr int kGridColumns = 10;
constexpr int kGridRows = 22;

// The group of a GI string's bulbs in the list, beside the device kinds' numbers.
constexpr int kGiGroup = 100;

QString gridCell(const QPointF& playfield)
{
    const int column = std::clamp(static_cast<int>(playfield.x() * kGridColumns), 0, kGridColumns - 1);
    const int row = std::clamp(static_cast<int>((1.0 - playfield.y()) * kGridRows), 0, kGridRows - 1);
    return QStringLiteral("%1%2").arg(QChar('A' + column)).arg(row + 1);
}

// The device's kind as the original game numbers it: a lamp, a flasher, a switch or a coil.
QString numberedKind(vpx::DeviceKind kind)
{
    switch (kind) {
    case vpx::DeviceKind::Switch:
        return PlayfieldPage::tr("Switch");
    case vpx::DeviceKind::Lamp:
        return PlayfieldPage::tr("Lamp");
    case vpx::DeviceKind::Flasher:
        return PlayfieldPage::tr("Flasher");
    case vpx::DeviceKind::Coil:
        return PlayfieldPage::tr("Coil");
    }
    return {};
}

} // namespace

PlayfieldCanvas::PlayfieldCanvas(QWidget* parent)
    : ZoomPicture(parent)
{
    setObjectName(QStringLiteral("playfieldCanvas"));
    setMouseTracking(true);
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
        if (m_dots[static_cast<std::size_t>(i)].faded) {
            continue;
        }
        const QPointF centre = toWidget(m_dots[static_cast<std::size_t>(i)].x,
                                        m_dots[static_cast<std::size_t>(i)].y);
        if (std::hypot(point.x() - centre.x(), point.y() - centre.y()) <= dotRadius() + 3) {
            return i;
        }
    }
    return -1;
}

double PlayfieldCanvas::dotRadius() const
{
    // About an insert's size: a playfield is some 20 inches wide, an insert one to two.
    return std::clamp(pictureRect().width() * m_markerScale * 0.012, 4.0, 40.0);
}

void PlayfieldCanvas::setGrid(bool shown, const wizard::Corners& corners)
{
    m_grid = shown;
    m_gridCorners = corners;
    update();
}

void PlayfieldCanvas::paintGrid(QPainter& painter)
{
    if (!m_grid || picture().isNull()) {
        return;
    }
    auto at = [&](double x, double y) {
        const wizard::Point p = wizard::playfieldToImage(m_gridCorners, {x, y});
        return toWidget(p.x, p.y);
    };
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    for (int c = 0; c <= kGridColumns; ++c) {
        const double x = static_cast<double>(c) / kGridColumns;
        painter.setPen(QPen(QColor(0, 0, 0, 150), 2.0));
        painter.drawLine(at(x, 0), at(x, 1));
        painter.setPen(QPen(QColor(255, 255, 255, 170), 1.0));
        painter.drawLine(at(x, 0), at(x, 1));
    }
    for (int r = 0; r <= kGridRows; ++r) {
        const double y = 1.0 - static_cast<double>(r) / kGridRows;
        painter.setPen(QPen(QColor(0, 0, 0, 150), 2.0));
        painter.drawLine(at(0, y), at(1, y));
        painter.setPen(QPen(QColor(255, 255, 255, 170), 1.0));
        painter.drawLine(at(0, y), at(1, y));
    }
    // The names: the columns' along the top and the bottom, the rows' along both sides.
    QFont font = painter.font();
    font.setPixelSize(std::clamp(static_cast<int>(dotRadius() * 1.4), 9, 28));
    font.setBold(true);
    painter.setFont(font);
    const double h = font.pixelSize() * 1.45;
    auto label = [&](const QPointF& centre, const QString& text) {
        const QRectF box(centre.x() - h * 0.8, centre.y() - h / 2, h * 1.6, h);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 160));
        painter.drawRoundedRect(box, 3, 3);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, text);
    };
    const double half = 0.5 / kGridRows;
    for (int c = 0; c < kGridColumns; ++c) {
        const double x = (c + 0.5) / kGridColumns;
        label(at(x, 1.0 - half), QString(QChar('A' + c)));
        label(at(x, half), QString(QChar('A' + c)));
    }
    for (int r = 0; r < kGridRows; ++r) {
        const double y = 1.0 - (r + 0.5) / kGridRows;
        label(at(0.5 / kGridColumns, y), QString::number(r + 1));
        label(at(1.0 - 0.5 / kGridColumns, y), QString::number(r + 1));
    }
    painter.restore();
}

QColor PlayfieldCanvas::giColor(int64_t string)
{
    static const QColor colors[] = {QColor(0xff, 0x8a, 0x3d), QColor(0x3d, 0xd6, 0xff), QColor(0xc0, 0x80, 0xff),
                                    QColor(0x7d, 0xe3, 0x6a), QColor(0xff, 0xd2, 0x3d)};
    return string >= 1 && string <= 5 ? colors[string - 1] : QColor(0xe0, 0xe0, 0xe0);
}

void PlayfieldCanvas::paintMarker(QPainter& painter, Marker marker, const QPointF& centre,
                                  double radius, bool selected, const QColor& color)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const double pen = std::max(1.0, radius / 5);
    QColor fill;
    switch (marker) {
    case Marker::Lamp:
        fill = QColor(0xff, 0xb0, 0x20);
        break;
    case Marker::Flasher:
        fill = QColor(0xff, 0xf0, 0x90);
        break;
    case Marker::Switch:
    case Marker::Opto:
        fill = QColor(0x40, 0xb8, 0xff);
        break;
    case Marker::Coil:
        fill = QColor(0x90, 0xe0, 0x50);
        break;
    case Marker::Gi:
        fill = QColor(0xff, 0xf4, 0xd0);
        break;
    }
    if (color.isValid()) {
        fill = color;
    }
    if (selected) {
        fill = QColor(0xff, 0x40, 0x40);
    }
    painter.setPen(QPen(Qt::black, pen));
    painter.setBrush(fill);
    const double r = radius;
    switch (marker) {
    case Marker::Lamp:
        painter.drawEllipse(centre, r, r);
        break;
    case Marker::Flasher: {
        // A smaller dot in a ring: the light of a dome all around.
        const double inner = r * 0.62;
        painter.drawEllipse(centre, inner, inner);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(Qt::black, pen * 2.6));
        painter.drawEllipse(centre, r, r);
        painter.setPen(QPen(fill, pen * 1.2));
        painter.drawEllipse(centre, r, r);
        break;
    }
    case Marker::Switch: {
        const double side = r * 0.9;
        painter.drawRoundedRect(QRectF(centre.x() - side, centre.y() - side, 2 * side, 2 * side),
                                side * 0.25, side * 0.25);
        break;
    }
    case Marker::Opto: {
        // A diamond with a line through it: the light beam the ball breaks.
        const double d = r * 1.2;
        const QPointF points[] = {{centre.x(), centre.y() - d}, {centre.x() + d, centre.y()},
                                  {centre.x(), centre.y() + d}, {centre.x() - d, centre.y()}};
        painter.drawPolygon(points, 4);
        painter.drawLine(QPointF(centre.x() - d * 0.55, centre.y()),
                         QPointF(centre.x() + d * 0.55, centre.y()));
        break;
    }
    case Marker::Coil: {
        QPointF points[6];
        for (int i = 0; i < 6; ++i) {
            const double angle = M_PI / 3 * i;
            points[i] = {centre.x() + r * 1.05 * std::cos(angle), centre.y() + r * 1.05 * std::sin(angle)};
        }
        painter.drawPolygon(points, 6);
        break;
    }
    case Marker::Gi: {
        // A small sun: a bulb and its light around it.
        painter.setPen(QPen(Qt::black, pen * 2.2, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 8; ++i) {
            const double angle = M_PI / 4 * i;
            const QPointF from(centre.x() + r * 0.6 * std::cos(angle), centre.y() + r * 0.6 * std::sin(angle));
            const QPointF to(centre.x() + r * 1.15 * std::cos(angle), centre.y() + r * 1.15 * std::sin(angle));
            painter.drawLine(from, to);
        }
        painter.setPen(QPen(fill, pen * 1.0, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 8; ++i) {
            const double angle = M_PI / 4 * i;
            const QPointF from(centre.x() + r * 0.6 * std::cos(angle), centre.y() + r * 0.6 * std::sin(angle));
            const QPointF to(centre.x() + r * 1.1 * std::cos(angle), centre.y() + r * 1.1 * std::sin(angle));
            painter.drawLine(from, to);
        }
        painter.setPen(QPen(Qt::black, pen));
        painter.drawEllipse(centre, r * 0.55, r * 0.55);
        break;
    }
    }
    painter.restore();
}

QIcon PlayfieldCanvas::markerIcon(Marker marker, const QColor& color)
{
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    paintMarker(painter, marker, QPointF(16, 16), 11, false, color);
    painter.end();
    return QIcon(pixmap);
}

void PlayfieldCanvas::setBoards(std::vector<BoardBox> boards, std::vector<BusStop> bus)
{
    m_boards = std::move(boards);
    m_bus = std::move(bus);
    m_draggingBoard = -1;
    m_turningBoard = -1;
    m_turnBy = 0;
    update();
}

void PlayfieldCanvas::setMarkerScale(double widthFraction)
{
    m_markerScale = widthFraction > 0 ? widthFraction : 1.0;
    update();
}

void PlayfieldCanvas::setRoute(std::vector<QPolygonF> route)
{
    m_route = std::move(route);
    m_routeConnection = -1;
    m_routeCorner = -1;
    update();
}

namespace {

double distanceToSegment(const QPointF& p, const QPointF& a, const QPointF& b)
{
    const QPointF ab = b - a;
    const double length = ab.x() * ab.x() + ab.y() * ab.y();
    const double t = length > 0 ? std::clamp(QPointF::dotProduct(p - a, ab) / length, 0.0, 1.0) : 0.0;
    const QPointF nearest = a + t * ab;
    return std::hypot(p.x() - nearest.x(), p.y() - nearest.y());
}

} // namespace

std::optional<std::pair<int, int>> PlayfieldCanvas::routeCornerAt(const QPointF& point) const
{
    const double reach = std::max(7.0, dotRadius() * 0.6);
    for (int c = 0; c < static_cast<int>(m_route.size()); ++c) {
        const QPolygonF& corners = m_route[static_cast<std::size_t>(c)];
        for (int i = static_cast<int>(corners.size()) - 1; i >= 0; --i) {
            const QPointF at = toWidget(corners[i].x(), corners[i].y());
            if (std::hypot(point.x() - at.x(), point.y() - at.y()) <= reach) {
                return std::pair{c, i};
            }
        }
    }
    return std::nullopt;
}

std::optional<std::pair<int, int>> PlayfieldCanvas::routeLineAt(const QPointF& point) const
{
    for (int c = 0; c + 1 < static_cast<int>(m_bus.size()); ++c) {
        QPolygonF path;
        path << toWidget(m_bus[static_cast<std::size_t>(c)].at.x(), m_bus[static_cast<std::size_t>(c)].at.y());
        if (c < static_cast<int>(m_route.size())) {
            for (const QPointF& corner : m_route[static_cast<std::size_t>(c)]) {
                path << toWidget(corner.x(), corner.y());
            }
        }
        path << toWidget(m_bus[static_cast<std::size_t>(c) + 1].at.x(), m_bus[static_cast<std::size_t>(c) + 1].at.y());
        for (int k = 0; k + 1 < path.size(); ++k) {
            if (distanceToSegment(point, path[k], path[k + 1]) <= 6) {
                return std::pair{c, k};
            }
        }
    }
    return std::nullopt;
}

void PlayfieldCanvas::setAreas(std::vector<Area> areas, const QRectF& sideView)
{
    m_areas = std::move(areas);
    m_sideView = sideView;
    update();
}

void PlayfieldCanvas::paintAreas(QPainter& painter)
{
    if (m_areas.empty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    auto onWidget = [this](const QRectF& rect) {
        return QRectF(toWidget(rect.left(), rect.top()), toWidget(rect.right(), rect.bottom())).normalized();
    };
    QFont font = painter.font();
    font.setPixelSize(std::clamp(static_cast<int>(dotRadius() * 1.6), 11, 26));
    font.setBold(true);
    QFont small = font;
    small.setBold(false);
    small.setPixelSize(std::max(10, font.pixelSize() * 3 / 4));
    const double line = QFontMetricsF(font).height();
    const double smallLine = QFontMetricsF(small).height();
    const QColor wood(0x6a, 0x48, 0x2a);
    const QColor floor(0xc8, 0xa8, 0x78);
    const QColor ink(0x3a, 0x28, 0x18);
    for (const Area& area : m_areas) {
        const QRectF inside = onWidget(area.rect);
        // The walls around it, as a box seen from above or from the front.
        const double wall = std::max(5.0, inside.width() * 0.035);
        const QRectF outside = inside.adjusted(-wall, -wall, wall, wall);
        painter.setPen(QPen(QColor(0x20, 0x14, 0x0a), 1.5));
        painter.setBrush(wood);
        painter.drawRect(outside);
        painter.setBrush(floor);
        painter.setPen(Qt::NoPen);
        painter.drawRect(inside);
        if (area.cabinet) {
            // The legs' brackets at the corners, the coin door in the front wall.
            painter.setPen(QPen(QColor(0x20, 0x14, 0x0a), 1.5));
            painter.setBrush(QColor(0x90, 0x90, 0x98));
            const double leg = wall * 1.6;
            for (const QPointF& corner : {outside.topLeft(), outside.topRight(), outside.bottomLeft(),
                                          outside.bottomRight()}) {
                painter.drawRect(QRectF(corner - QPointF(leg / 2, leg / 2), QSizeF(leg, leg)));
            }
            const QRectF door(inside.center().x() - inside.width() * 0.18, outside.bottom() - wall * 1.4,
                              inside.width() * 0.36, wall * 1.8);
            painter.setBrush(QColor(0x30, 0x30, 0x34));
            painter.drawRect(door);
            painter.setPen(QPen(QColor(0xd0, 0xb0, 0x40), 2));
            painter.drawLine(QPointF(door.center().x() - door.width() * 0.15, door.center().y()),
                             QPointF(door.center().x() + door.width() * 0.15, door.center().y()));
        }
        // Its name inside at the top, what is at its top and bottom edge in small letters.
        painter.setFont(font);
        painter.setPen(ink);
        painter.drawText(QRectF(inside.left() + 6, inside.top() + 4, inside.width() - 12, line),
                         Qt::AlignLeft | Qt::AlignTop, area.title);
        painter.setFont(small);
        if (!area.top.isEmpty()) {
            painter.drawText(QRectF(inside.left() + 6, inside.top() + 4 + line, inside.width() - 12, smallLine * 3),
                             Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, area.top);
        }
        if (!area.bottom.isEmpty()) {
            painter.drawText(QRectF(inside.left(), inside.bottom() - smallLine - 4, inside.width(), smallLine),
                             Qt::AlignHCenter | Qt::AlignBottom, area.bottom);
        }
    }
    if (!m_sideView.isEmpty()) {
        // The machine from the side, the front on the left: the cabinet's bottom and the
        // backbox's back wall, the areas above, drawn bold. Some 131 cm long, 41 cm high at the
        // front and 60 at the back, the backbox 71 cm high and some 27 deep, on legs.
        const QRectF box = onWidget(m_sideView);
        painter.setFont(small);
        painter.setPen(QColor(0xd0, 0xd0, 0xd0));
        painter.drawText(QRectF(box.left(), box.top(), box.width(), smallLine), Qt::AlignLeft | Qt::AlignTop,
                         tr("Seen from the side:"));
        const QRectF drawing = box.adjusted(smallLine * 3, smallLine * 1.5, 0, -smallLine * 2);
        const double unitsWide = 140;
        const double unitsHigh = 165;
        const double scale = std::min(drawing.width() / unitsWide, drawing.height() / unitsHigh);
        const QPointF origin(drawing.center().x() - unitsWide * scale / 2,
                             drawing.center().y() + unitsHigh * scale / 2);
        auto at = [&](double x, double y) { return QPointF(origin.x() + (x + 4) * scale, origin.y() - y * scale); };
        const double legs = 30;
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(0xd0, 0xd0, 0xd0), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF body[] = {at(0, legs), at(131, legs), at(131, legs + 60), at(0, legs + 41)};
        painter.drawPolygon(body, 4);
        const QPointF head[] = {at(104, legs + 60), at(131, legs + 60), at(131, legs + 131), at(104, legs + 131)};
        painter.drawPolygon(head, 4);
        painter.drawLine(at(6, legs), at(6, 0));
        painter.drawLine(at(125, legs), at(125, 0));
        painter.setPen(QPen(floor, 6, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(at(2, legs + 2), at(129, legs + 2));
        painter.drawLine(at(128.5, legs + 63), at(128.5, legs + 128));
        painter.setPen(QColor(0xd0, 0xd0, 0xd0));
        // Beside what they name, never clipped.
        const int free = Qt::TextDontClip;
        painter.drawText(QRectF(at(-3, legs + 20).x() - 1, at(-3, legs + 20).y() - smallLine / 2, 1, smallLine),
                         Qt::AlignRight | Qt::AlignVCenter | free, tr("front"));
        painter.drawText(QRectF(at(65, 0).x(), at(65, 0).y() + 2, 1, smallLine),
                         Qt::AlignHCenter | Qt::AlignTop | free, tr("cabinet bottom (bold)"));
        painter.drawText(QRectF(at(100, legs + 110).x(), at(100, legs + 110).y(), 1, smallLine),
                         Qt::AlignRight | Qt::AlignTop | free, tr("backbox (bold)"));
    }
    painter.restore();
}

int PlayfieldCanvas::boardAt(const QPointF& point) const
{
    for (int i = static_cast<int>(m_boards.size()) - 1; i >= 0; --i) {
        QPolygonF outline;
        for (const QPointF& corner : m_boards[static_cast<std::size_t>(i)].outline) {
            outline << toWidget(corner.x(), corner.y());
        }
        if (outline.containsPoint(point, Qt::OddEvenFill)) {
            return i;
        }
    }
    return -1;
}

int PlayfieldCanvas::boardCornerAt(const QPointF& point) const
{
    const double reach = std::max(8.0, dotRadius() * 0.8);
    for (int i = static_cast<int>(m_boards.size()) - 1; i >= 0; --i) {
        for (const QPointF& corner : m_boards[static_cast<std::size_t>(i)].outline) {
            const QPointF at = toWidget(corner.x(), corner.y());
            if (std::hypot(point.x() - at.x(), point.y() - at.y()) <= reach) {
                return i;
            }
        }
    }
    return -1;
}

namespace {

// The pointer's angle around a centre on the widget, in degrees counter-clockwise as shown.
double angleAround(const QPointF& centre, const QPointF& point)
{
    return std::atan2(centre.y() - point.y(), point.x() - centre.x()) * 180.0 / M_PI;
}

// A circular arrow: the pointer over a board's corner, which turns it.
QCursor turnCursor()
{
    QPixmap pixmap(24, 24);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    for (const auto& [color, width] : {std::pair{QColor(Qt::white), 4.0}, std::pair{QColor(Qt::black), 2.0}}) {
        painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
        painter.setBrush(Qt::NoBrush);
        painter.drawArc(QRectF(4, 4, 16, 16), 30 * 16, 260 * 16);
        painter.setBrush(color);
        const QPointF head[] = {{19.5, 1.5}, {21.5, 10.5}, {13, 8}};
        painter.drawPolygon(head, 3);
    }
    painter.end();
    return QCursor(pixmap, 12, 12);
}

} // namespace

void PlayfieldCanvas::paintBoards(QPainter& painter)
{
    paintAreas(painter);
    if (m_boards.empty() && m_bus.empty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font = painter.font();
    font.setPixelSize(std::clamp(static_cast<int>(dotRadius() * 1.3), 9, 22));
    font.setBold(true);
    painter.setFont(font);
    const QFontMetricsF metrics(font);

    // The bus first, below the boards: a line through its stops in the cable's order.
    // With the corners the cable was laid with.
    QPolygonF line;
    QPolygonF corners;
    for (std::size_t i = 0; i < m_bus.size(); ++i) {
        line << toWidget(m_bus[i].at.x(), m_bus[i].at.y());
        if (i + 1 < m_bus.size() && i < m_route.size()) {
            for (const QPointF& corner : m_route[i]) {
                line << toWidget(corner.x(), corner.y());
                corners << line.back();
            }
        }
    }
    if (line.size() > 1) {
        painter.setPen(QPen(QColor(0, 0, 0, 170), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(line);
        painter.setPen(QPen(QColor(0x30, 0xd0, 0xff), 3, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(line);
    }
    painter.setPen(QPen(QColor(0x10, 0x30, 0x40), 1.5));
    painter.setBrush(QColor(0x30, 0xd0, 0xff));
    for (const QPointF& corner : corners) {
        painter.drawEllipse(corner, 4.5, 4.5);
    }
    for (const BusStop& stop : m_bus) {
        if (stop.placed) {
            continue;
        }
        // Off the playfield: a tag at the edge, the master's or a board's in the cabinet or
        // the backbox.
        const QPointF at = toWidget(stop.at.x(), stop.at.y());
        QRectF tag(QPointF(), metrics.size(0, stop.label) + QSizeF(12, 6));
        tag.moveCenter(at);
        painter.setPen(QPen(QColor(0x30, 0xd0, 0xff), 2));
        painter.setBrush(QColor(0x10, 0x30, 0x40, 230));
        painter.drawRoundedRect(tag, 5, 5);
        painter.setPen(Qt::white);
        painter.drawText(tag, Qt::AlignCenter, stop.label);
    }

    for (const BoardBox& board : m_boards) {
        QPolygonF outline;
        for (const QPointF& corner : board.outline) {
            outline << toWidget(corner.x(), corner.y());
        }
        const bool selected = !m_selected.empty() && board.id == m_selected;
        painter.setPen(QPen(selected ? QColor(0xff, 0x40, 0x40) : QColor(0x20, 0x20, 0x20), 2));
        painter.setBrush(selected       ? QColor(0x80, 0x20, 0x20, 200)
                         : board.master ? QColor(0x10, 0x40, 0x70, 220)
                                        : QColor(0x10, 0x60, 0x30, 200));
        painter.drawPolygon(outline);
        if (outline.size() >= 2) {
            // Its top edge in KiCad, so that a turn shows.
            painter.setPen(QPen(QColor(0xff, 0xe0, 0x60), 4, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(outline[0], outline[1]);
        }
        if (selected) {
            // Its corners: grabbed, they turn it.
            painter.setPen(QPen(QColor(0x20, 0x20, 0x20), 1.5));
            painter.setBrush(Qt::white);
            const double handle = std::max(4.0, dotRadius() * 0.45);
            for (const QPointF& corner : outline) {
                painter.drawEllipse(corner, handle, handle);
            }
        }
        // Its number in the middle, its place on the bus in a circle at its corner, the jumper
        // that ends the bus below it: short, so that boards side by side stay readable. The
        // rest is in the list and in its tooltip.
        const QPointF centre = toWidget(board.centre.x(), board.centre.y());
        const QRectF bounds = outline.boundingRect();
        QFont number = font;
        number.setPixelSize(std::clamp(static_cast<int>(std::min(bounds.width(), bounds.height()) * 0.38),
                                       9, font.pixelSize() + 6));
        painter.setFont(number);
        const QFontMetricsF numberMetrics(number);
        QRectF box(QPointF(), numberMetrics.size(0, board.label) + QSizeF(6, 2));
        box.moveCenter(centre);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 140));
        painter.drawRoundedRect(box, 3, 3);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, board.label);
        QFont tiny = font;
        tiny.setPixelSize(std::max(8, number.pixelSize() * 3 / 4));
        painter.setFont(tiny);
        const QFontMetricsF tinyMetrics(tiny);
        if (board.bus > 0) {
            const QString bus = QString::number(board.bus);
            const double r = std::max(tinyMetrics.height(), tinyMetrics.horizontalAdvance(bus) + 4) / 2 + 1;
            const QPointF at = bounds.topRight() + QPointF(-r * 0.6, r * 0.6);
            painter.setPen(QPen(QColor(0x10, 0x30, 0x40), 1.5));
            painter.setBrush(QColor(0x30, 0xd0, 0xff));
            painter.drawEllipse(at, r, r);
            painter.setPen(QColor(0x05, 0x15, 0x20));
            painter.drawText(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r), Qt::AlignCenter, bus);
        }
        if (!board.badge.isEmpty()) {
            QRectF tag(QPointF(), tinyMetrics.size(0, board.badge) + QSizeF(6, 2));
            tag.moveCenter(QPointF(bounds.center().x(), bounds.bottom()));
            painter.setPen(QPen(QColor(0x40, 0x30, 0x00), 1));
            painter.setBrush(QColor(0xff, 0xe0, 0x60));
            painter.drawRoundedRect(tag, 3, 3);
            painter.setPen(QColor(0x30, 0x20, 0x00));
            painter.drawText(tag, Qt::AlignCenter, board.badge);
        }
        painter.setFont(font);
    }
    if (m_turningBoard >= 0 && m_turningBoard < static_cast<int>(m_boards.size())) {
        // How far it turns, beside its centre.
        const QString turn = QStringLiteral("%1%2°").arg(m_turnBy > 0 ? QStringLiteral("+") : QString()).arg(m_turnBy, 0, 'f', 0);
        QRectF tag(QPointF(), metrics.size(0, turn) + QSizeF(10, 6));
        tag.moveCenter(m_turnCentre - QPointF(0, metrics.height() * 2));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 190));
        painter.drawRoundedRect(tag, 4, 4);
        painter.setPen(Qt::white);
        painter.drawText(tag, Qt::AlignCenter, turn);
    }
    painter.restore();
}

void PlayfieldCanvas::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    paintPicture(painter);
    paintGrid(painter);
    // Dots and their numbers grow with the picture, as an insert does when zoomed in.
    const double radius = dotRadius();
    QFont font = painter.font();
    font.setPixelSize(std::clamp(static_cast<int>(radius * 1.5), 9, 32));
    font.setBold(true);
    painter.setFont(font);
    const double labelHeight = font.pixelSize() * 1.6;
    for (const Dot& dot : m_dots) {
        if (!dot.faded) {
            continue;
        }
        // Beside the boards: where the devices are, small and pale.
        painter.setOpacity(0.55);
        paintMarker(painter, dot.marker, toWidget(dot.x, dot.y), radius * 0.6, false, dot.color);
        painter.setOpacity(1.0);
    }
    paintBoards(painter);
    painter.setFont(font);
    for (const Dot& dot : m_dots) {
        if (dot.faded) {
            continue;
        }
        const QPointF centre = toWidget(dot.x, dot.y);
        const bool selected =
            !m_selected.empty() && (dot.id == m_selected || dot.group == m_selected);
        const double r = selected ? radius * 1.35 : radius;
        paintMarker(painter, dot.marker, centre, r, selected, dot.color);
        const QRectF labelRect(centre.x() + r + 2, centre.y() - labelHeight / 2, 12 * labelHeight,
                               labelHeight);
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
    m_routeMade = false;
    // A corner of the bus cable: dragged.
    if (m_dragging < 0) {
        if (const std::optional<std::pair<int, int>> corner = routeCornerAt(event->position())) {
            m_routeConnection = corner->first;
            m_routeCorner = corner->second;
            m_turningBoard = -1;
            m_draggingBoard = -1;
            return;
        }
    }
    m_turningBoard = m_dragging < 0 ? boardCornerAt(event->position()) : -1;
    if (m_turningBoard >= 0) {
        // A corner: turns the board around its centre.
        const BoardBox& board = m_boards[static_cast<std::size_t>(m_turningBoard)];
        m_turnOutline.clear();
        for (const QPointF& corner : board.outline) {
            m_turnOutline << toWidget(corner.x(), corner.y());
        }
        m_turnCentre = toWidget(board.centre.x(), board.centre.y());
        m_turnFrom = angleAround(m_turnCentre, event->position());
        m_turnBy = 0;
        m_draggingBoard = -1;
        Q_EMIT dotSelected(board.id);
        return;
    }
    m_draggingBoard = m_dragging < 0 ? boardAt(event->position()) : -1;
    if (m_dragging >= 0) {
        Q_EMIT dotSelected(m_dots[static_cast<std::size_t>(m_dragging)].id);
    } else if (m_draggingBoard >= 0) {
        m_dragFrom = toPicture(event->position());
        Q_EMIT dotSelected(m_boards[static_cast<std::size_t>(m_draggingBoard)].id);
    } else if (const std::optional<std::pair<int, int>> line = routeLineAt(event->position())) {
        // The bus cable's line: a corner made where it is grabbed, dragged from there.
        if (m_route.size() < m_bus.size() - 1) {
            m_route.resize(m_bus.size() - 1);
        }
        QPolygonF& corners = m_route[static_cast<std::size_t>(line->first)];
        corners.insert(line->second, toPicture(event->position()));
        m_routeConnection = line->first;
        m_routeCorner = line->second;
        m_routeMade = true;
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
    if (m_routeConnection >= 0 && m_routeConnection < static_cast<int>(m_route.size())) {
        QPolygonF& corners = m_route[static_cast<std::size_t>(m_routeConnection)];
        if (m_routeCorner >= 0 && m_routeCorner < corners.size()) {
            setCursor(Qt::ClosedHandCursor);
            corners[m_routeCorner] = toPicture(event->position());
            m_moved = true;
            update();
        }
        return;
    }
    if (m_turningBoard >= 0 && m_turningBoard < static_cast<int>(m_boards.size())) {
        double by = angleAround(m_turnCentre, event->position()) - m_turnFrom;
        by = std::remainder(by, 360.0);
        // Whole degrees; with Shift, steps of 15.
        const double step = event->modifiers().testFlag(Qt::ShiftModifier) ? 15.0 : 1.0;
        by = std::round(by / step) * step;
        if (by == 0) {
            by = 0; // not -0
        }
        m_turnBy = by;
        const double angle = -by * M_PI / 180.0; // the widget's y points down
        BoardBox& board = m_boards[static_cast<std::size_t>(m_turningBoard)];
        QPolygonF outline;
        for (const QPointF& corner : m_turnOutline) {
            const QPointF d = corner - m_turnCentre;
            const QPointF turned(d.x() * std::cos(angle) - d.y() * std::sin(angle),
                                 d.x() * std::sin(angle) + d.y() * std::cos(angle));
            outline << toPicture(m_turnCentre + turned);
        }
        board.outline = outline;
        m_moved = true;
        update();
        return;
    }
    if (m_draggingBoard >= 0 && m_draggingBoard < static_cast<int>(m_boards.size())) {
        setCursor(Qt::ClosedHandCursor);
        const QPointF at = toPicture(event->position());
        const QPointF by = at - m_dragFrom;
        m_dragFrom = at;
        BoardBox& board = m_boards[static_cast<std::size_t>(m_draggingBoard)];
        board.outline.translate(by);
        board.centre += by;
        for (BusStop& stop : m_bus) {
            if (stop.placed && stop.id == board.id) {
                stop.at += by;
            }
        }
        m_moved = true;
        update();
        return;
    }
    if (m_dragging < 0 || m_dragging >= static_cast<int>(m_dots.size())) {
        // A hand over a dot or a board: it can be dragged; a turning arrow over a board's
        // corner.
        if (dotAt(event->position()) < 0 && boardCornerAt(event->position()) >= 0 &&
            !routeCornerAt(event->position())) {
            static const QCursor turning = turnCursor();
            setCursor(turning);
        } else if (dotAt(event->position()) < 0 && boardAt(event->position()) < 0 &&
                   (routeCornerAt(event->position()) || routeLineAt(event->position()))) {
            // The bus cable: grabbed, it gets a corner or moves one.
            setCursor(Qt::SizeAllCursor);
        } else {
            setCursor(dotAt(event->position()) >= 0 || boardAt(event->position()) >= 0
                          ? Qt::OpenHandCursor
                          : Qt::ArrowCursor);
        }
        return;
    }
    if (m_live) {
        return;
    }
    setCursor(Qt::ClosedHandCursor);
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
    if (m_routeConnection >= 0 && m_routeConnection < static_cast<int>(m_route.size())) {
        const int connection = m_routeConnection;
        QPolygonF& corners = m_route[static_cast<std::size_t>(connection)];
        if (!m_moved && m_routeMade && m_routeCorner >= 0 && m_routeCorner < corners.size()) {
            // A click on the line, not a drag: no corner.
            corners.remove(m_routeCorner);
        }
        const bool changed = m_moved;
        m_routeConnection = -1;
        m_routeCorner = -1;
        m_routeMade = false;
        m_moved = false;
        m_dragging = -1;
        if (changed) {
            Q_EMIT routeChanged(connection, corners);
        }
        update();
        return;
    }
    if (m_turningBoard >= 0 && m_turningBoard < static_cast<int>(m_boards.size())) {
        const std::string id = m_boards[static_cast<std::size_t>(m_turningBoard)].id;
        const double by = m_turnBy;
        m_turningBoard = -1;
        m_turnBy = 0;
        m_moved = false;
        if (by != 0) {
            Q_EMIT boardRotated(id, by, true);
        } else {
            update();
        }
        return;
    }
    if (m_draggingBoard >= 0 && m_moved && m_draggingBoard < static_cast<int>(m_boards.size())) {
        const BoardBox board = m_boards[static_cast<std::size_t>(m_draggingBoard)];
        m_draggingBoard = -1;
        Q_EMIT boardMoved(board.id, board.centre.x(), board.centre.y());
    }
    m_draggingBoard = -1;
    m_dragging = -1;
    m_moved = false;
    setCursor(dotAt(event->position()) >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
}

bool PlayfieldCanvas::event(QEvent* event)
{
    if (event->type() == QEvent::ToolTip) {
        // A board's or a bus stop's details where the pointer rests.
        const auto* help = static_cast<QHelpEvent*>(event);
        QString text;
        if (const int board = boardAt(help->pos()); board >= 0) {
            text = m_boards[static_cast<std::size_t>(board)].details;
        } else {
            for (const BusStop& stop : m_bus) {
                const QPointF at = toWidget(stop.at.x(), stop.at.y());
                if (!stop.placed && std::hypot(help->pos().x() - at.x(), help->pos().y() - at.y()) < 14) {
                    text = stop.details;
                }
            }
        }
        if (text.isEmpty()) {
            QToolTip::hideText();
            event->ignore();
        } else {
            QToolTip::showText(help->globalPos(), text, this);
        }
        return true;
    }
    return ZoomPicture::event(event);
}

void PlayfieldCanvas::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (const std::optional<std::pair<int, int>> corner = routeCornerAt(event->position())) {
        // A corner of the bus cable: taken away.
        QPolygonF corners = m_route[static_cast<std::size_t>(corner->first)];
        corners.remove(corner->second);
        m_route[static_cast<std::size_t>(corner->first)] = corners;
        Q_EMIT routeChanged(corner->first, corners);
        update();
        return;
    }
    const int index = dotAt(event->position());
    if (index >= 0) {
        Q_EMIT openRequested(m_dots[static_cast<std::size_t>(index)].id);
    } else if (const int board = boardAt(event->position()); board >= 0) {
        Q_EMIT openRequested(m_boards[static_cast<std::size_t>(board)].id);
    }
}

void PlayfieldCanvas::contextMenuEvent(QContextMenuEvent* event)
{
    const int index = dotAt(event->pos());
    if (m_live) {
        if (index >= 0) {
            Q_EMIT dotHeld(m_dots[static_cast<std::size_t>(index)].id);
        }
        return;
    }
    const std::optional<std::pair<int, int>> corner = index < 0 ? routeCornerAt(event->pos()) : std::nullopt;
    const std::optional<std::pair<int, int>> line =
        index < 0 && !corner && boardAt(event->pos()) < 0 ? routeLineAt(event->pos()) : std::nullopt;
    if (corner || line) {
        // The bus cable: a corner taken away, or its connection straight again.
        const int connection = corner ? corner->first : line->first;
        const bool hasCorners = connection < static_cast<int>(m_route.size()) &&
                                !m_route[static_cast<std::size_t>(connection)].isEmpty();
        QMenu menu(this);
        if (corner) {
            const int at = corner->second;
            menu.addAction(tr("Remove Corner"), this, [this, connection, at] {
                QPolygonF corners = m_route[static_cast<std::size_t>(connection)];
                corners.remove(at);
                m_route[static_cast<std::size_t>(connection)] = corners;
                Q_EMIT routeChanged(connection, corners);
                update();
            });
        }
        QAction* straight = menu.addAction(tr("Straight Line Here"), this, [this, connection] {
            m_route[static_cast<std::size_t>(connection)].clear();
            Q_EMIT routeChanged(connection, {});
            update();
        });
        straight->setEnabled(hasCorners);
        menu.exec(event->globalPos());
        return;
    }
    if (index < 0) {
        const int board = boardAt(event->pos());
        if (board < 0) {
            return;
        }
        // A board: turned in quarters, or to an angle, as it fits between the parts below.
        const std::string id = m_boards[static_cast<std::size_t>(board)].id;
        QMenu menu(this);
        menu.addAction(tr("Turn Left (90°)"), this, [this, id] { Q_EMIT boardRotated(id, 90, true); });
        menu.addAction(tr("Turn Right (90°)"), this, [this, id] { Q_EMIT boardRotated(id, -90, true); });
        menu.addAction(tr("Turn to an Angle..."), this, [this, id] {
            bool ok = false;
            const double degrees = QInputDialog::getDouble(
                this, tr("Turn Board"), tr("Angle in degrees, counter-clockwise as shown:"), 0,
                -360, 360, 0, &ok);
            if (ok) {
                Q_EMIT boardRotated(id, degrees, false);
            }
        });
        menu.addSeparator();
        menu.addAction(tr("Open in Form"), this, [this, id] { Q_EMIT openRequested(id); });
        menu.addAction(tr("Take Off the Playfield"), this, [this, id] { Q_EMIT removeRequested(id); });
        menu.exec(event->globalPos());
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
    , m_devices(new QTreeWidget(this))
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
    m_showBox->addItem(tr("GI"), static_cast<int>(Show::Gi));
    m_showBox->addItem(tr("Boards, from below"), static_cast<int>(Show::Boards));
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
    // From the project's VPX table without asking (VpxTableImport.h, knownTable()); another one
    // from the menu, or when there is none.
    m_fromTableButton = new QToolButton(this);
    m_fromTableButton->setObjectName(QStringLiteral("playfieldFromVpx"));
    m_fromTableButton->setPopupMode(QToolButton::MenuButtonPopup);
    m_fromTableButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    auto takeTable = [this](const std::optional<std::filesystem::path>& table) {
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
            this, m_variant, nullptr, table);
    };
    connect(m_fromTableButton, &QToolButton::clicked, this,
            [this, takeTable] { takeTable(knownTable(*m_game, m_variant)); });
    auto* otherTableMenu = new QMenu(m_fromTableButton);
    otherTableMenu->addAction(tr("Choose Another Table..."), this,
                              [takeTable] { takeTable(std::nullopt); });
    m_fromTableButton->setMenu(otherTableMenu);
    row->addWidget(m_fromTableButton);
    auto* corners = new QPushButton(tr("Set Corners..."), this);
    corners->setObjectName(QStringLiteral("playfieldCorners"));
    corners->setToolTip(tr("Click the four corners of the playfield on the picture, so that "
                           "positions are drawn where they are on a scan of a manual page."));
    connect(corners, &QPushButton::clicked, this, &PlayfieldPage::startSettingCorners);
    row->addWidget(corners);
    // From below, the plywood with its holes and inserts instead of the art.
    m_undersideButton = new QToolButton(this);
    m_undersideButton->setObjectName(QStringLiteral("playfieldUnderside"));
    m_undersideButton->setPopupMode(QToolButton::MenuButtonPopup);
    m_undersideButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_undersideButton->hide();
    auto drawUnderside = [this](const QString& file) {
        std::optional<vpx::UnpackedTable> table;
        if (file.isEmpty()) {
            QString chosen;
            table = chooseAndReadTable(this, &chosen);
        } else {
            table = readTableFile(this, file);
        }
        if (table) {
            if (const std::optional<std::string> png = undersidePng(*table)) {
                setUnderside(*png);
            }
        }
    };
    connect(m_undersideButton, &QToolButton::clicked, this,
            [this, drawUnderside] { drawUnderside(m_knownTable); });
    auto* otherUndersideMenu = new QMenu(m_undersideButton);
    otherUndersideMenu->addAction(tr("Choose Another Table..."), this,
                                  [drawUnderside] { drawUnderside(QString()); });
    m_undersideButton->setMenu(otherUndersideMenu);
    row->addWidget(m_undersideButton);
    m_suggestButton = new QPushButton(tr("Take Likely Mounts"), this);
    m_suggestButton->setObjectName(QStringLiteral("playfieldSuggestMounts"));
    m_suggestButton->setToolTip(tr("Sets Built in on the boards built in nowhere yet as their "
                                   "names suggest (Playfield, Cabinet, Backbox), in one step."));
    m_suggestButton->hide();
    connect(m_suggestButton, &QPushButton::clicked, this, &PlayfieldPage::takeSuggestedMounts);
    row->addWidget(m_suggestButton);
    m_gridBox = new QCheckBox(tr("Grid"), this);
    m_gridBox->setObjectName(QStringLiteral("playfieldGrid"));
    m_gridBox->setToolTip(tr("A grid over the playfield: columns A to J from the left, rows 1 to "
                             "22 from the top. The list names each device's cell."));
    m_gridBox->setChecked(lastGrid());
    connect(m_gridBox, &QCheckBox::toggled, this, [this](bool on) {
        lastGrid() = on;
        m_canvas->setGrid(on, m_corners);
    });
    row->addWidget(m_gridBox);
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
    m_devices->setHeaderHidden(true);
    m_devices->setRootIsDecorated(true);
    // The list, and below it, with the boards, what to set on the RS485 bus.
    auto* side = new QWidget(this);
    auto* sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->addWidget(m_devices, 1);
    m_busNotes = new QLabel(side);
    m_busNotes->setObjectName(QStringLiteral("playfieldBusNotes"));
    m_busNotes->setWordWrap(true);
    m_busNotes->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_busNotes->hide();
    sideLayout->addWidget(m_busNotes);
    splitter->addWidget(side);
    splitter->addWidget(m_canvas);
    splitter->setStretchFactor(1, 3);
    layout->addWidget(splitter, 1);
    setMinimumHeight(520);

    connect(m_devices, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem* item, QTreeWidgetItem*) {
                m_canvas->setSelected(item ? toUtf8(item->data(0, kIdRole).toString()) : std::string());
            });
    connect(m_devices, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        const std::vector<std::string> ids = members(toUtf8(item->data(0, kIdRole).toString()));
        if (!ids.empty()) {
            Q_EMIT openRequested(ids.front());
        }
    });
    connect(m_canvas, &PlayfieldCanvas::dotSelected, this, &PlayfieldPage::selectDevice);
    connect(m_canvas, &PlayfieldCanvas::dotMoved, this,
            [this](const std::string& id, double x, double y) { place(id, QPointF(x, y)); });
    connect(m_canvas, &PlayfieldCanvas::placeRequested, this, [this](double x, double y) {
        if (settingCorners()) {
            const QPointF onPlayfield = playfieldPicturePoint(QPointF(x, y));
            cornerClicked(onPlayfield.x(), onPlayfield.y());
            return;
        }
        const std::string id = selectedDevice();
        if (m_show == Show::Boards) {
            if (!id.empty()) {
                placeBoard(id, QPointF(x, y));
            }
            return;
        }
        if (m_show == Show::Gi && !id.empty()) {
            // A GI string chosen: its next bulb not placed yet; a bulb chosen: it, then the
            // next of its string not placed yet. Its string stays open.
            std::string bulb = id;
            if (const auto it = m_groups.find(id); it != m_groups.end()) {
                bulb.clear();
                for (const std::string& member : it->second) {
                    if (!m_positions[member]) {
                        bulb = member;
                        break;
                    }
                }
            }
            if (!bulb.empty()) {
                place(bulb, QPointF(x, y));
                std::string next;
                for (const auto& [group, members] : m_groups) {
                    if (std::find(members.begin(), members.end(), bulb) == members.end()) {
                        continue;
                    }
                    for (const std::string& member : members) {
                        if (!m_positions[member]) {
                            next = member;
                            break;
                        }
                    }
                }
                selectDevice(next.empty() ? bulb : next);
            }
            return;
        }
        if (!id.empty()) {
            place(id, QPointF(x, y));
            // On to the next entry not placed yet, for placing them one after the other.
            const QTreeWidgetItem* current = m_devices->currentItem();
            const int from = current ? m_devices->indexOfTopLevelItem(current->parent() ? current->parent()
                                                                                       : const_cast<QTreeWidgetItem*>(current))
                                     : -1;
            for (int i = from + 1; i < m_devices->topLevelItemCount(); ++i) {
                QTreeWidgetItem* next = m_devices->topLevelItem(i);
                if (!placed(toUtf8(next->data(0, kIdRole).toString()))) {
                    m_devices->setCurrentItem(next);
                    break;
                }
            }
        }
    });
    connect(m_canvas, &PlayfieldCanvas::boardMoved, this,
            [this](const std::string& id, double x, double y) { placeBoard(id, QPointF(x, y)); });
    connect(m_canvas, &PlayfieldCanvas::boardRotated, this, &PlayfieldPage::turnBoard);
    connect(m_canvas, &PlayfieldCanvas::routeChanged, this, &PlayfieldPage::setBusRoute);
    connect(m_canvas, &PlayfieldCanvas::openRequested, this, [this](const std::string& id) {
        const std::vector<std::string> ids = members(id);
        if (!ids.empty()) {
            Q_EMIT openRequested(ids.front());
        }
    });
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
        if (isPicture(asset.path) && asset.path.rfind(vpx::kUndersideFolder, 0) != 0 &&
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
    const bool isGi = model::isGiOutput(component);
    const bool isCoil = component.kind == ComponentKind::Output && !isLamp && !isGi;
    switch (m_show) {
    case Show::Switches:
        return isSwitch;
    case Show::Lamps:
        return isLamp;
    case Show::Coils:
        return isCoil;
    case Show::All:
        return isSwitch || isLamp || isCoil;
    case Show::Gi:
        return isGi || (component.kind == ComponentKind::Led && role == "gi");
    case Show::Boards:
        return false;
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
    // The same picture again (a dot dropped, a device renamed) keeps its zoom and place.
    const bool same = path == m_picture;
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
    m_canvas->setPicture(pixmap, same);
    const std::optional<wizard::Corners> corners =
        path.empty() ? std::nullopt : wizard::locationCorners(*m_game, path);
    m_hasCorners = corners.has_value();
    m_corners = corners.value_or(wizard::uprightCorners());
    updateCornerNote();
}

void PlayfieldPage::fill()
{
    const std::optional<std::filesystem::path> table = knownTable(*m_game, m_variant);
    m_fromTableButton->setText(table ? tr("From VPX Table") : tr("From VPX Table..."));
    m_fromTableButton->setToolTip(
        (table ? fromUtf8(io::utf8FromPath(*table)) + QStringLiteral("\n") : QString()) +
        tr("The playfield picture and where the switches, lamps, flashers and coils are, from a "
           "finished Visual Pinball X table: the project's when it has one, else one to choose."));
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

    m_canvas->setGrid(m_gridBox->isChecked(), m_corners);
    const std::string selected = selectedDevice();
    m_devices->clear();
    m_groups.clear();
    if (m_show == Show::Boards) {
        fillBoards(selected);
        return;
    }
    m_canvas->setMirrored(false);
    m_canvas->setBoards({}, {});
    m_canvas->setAreas({});
    m_canvas->setRoute({});
    m_canvas->setMarkerScale(1.0);
    m_layout = {};
    m_busNotes->hide();
    m_undersideButton->hide();
    m_suggestButton->hide();

    // The entries: one per number of the original game, its devices below it when it has
    // several (an insert lit by two LEDs, a jet by five); devices without a number on their own.
    struct Entry {
        std::string id;
        std::optional<vpx::DeviceKind> kind;
        int64_t number = 0;
        std::vector<const Component*> devices;
        // A GI string: always a group, its bulbs placed one by one.
        bool gi = false;
    };
    std::vector<Entry> entries;
    std::map<std::pair<int, int64_t>, std::size_t> byNumber;
    for (const Component& component : m_game->components()) {
        if (!shows(component)) {
            continue;
        }
        if (m_show == Show::Gi) {
            // A GI string's bulbs together under it, each placed on its own.
            const int64_t number = model::intField(component.fields, "number");
            const auto key = std::make_pair(kGiGroup, number);
            if (const auto it = byNumber.find(key); it != byNumber.end()) {
                entries[it->second].devices.push_back(&component);
                continue;
            }
            byNumber[key] = entries.size();
            entries.push_back({component.id, std::nullopt, number, {&component}, true});
            continue;
        }
        const std::optional<vpx::DeviceKind> kind = vpx::deviceKind(component);
        if (kind && (component.fields.find("number") || model::mixesLamps(component.fields))) {
            // On a variant's page, the number the variant gives the LED (runtime::variantNumber()).
            const int64_t number = numberOf(component);
            const auto key = std::make_pair(static_cast<int>(*kind), number);
            if (const auto it = byNumber.find(key); it != byNumber.end()) {
                entries[it->second].devices.push_back(&component);
                continue;
            }
            byNumber[key] = entries.size();
            entries.push_back({component.id, kind, number, {&component}});
        } else {
            entries.push_back({component.id, std::nullopt, 0, {&component}});
        }
    }

    std::vector<PlayfieldCanvas::Dot> dots;
    int placedCount = 0;
    auto placeOf = [this](const Component& component) { return m_positions[component.id]; };
    auto describe = [](const Component& component) {
        return fromUtf8(model::textField(component.fields, "description"));
    };
    QTreeWidgetItem* current = nullptr;
    for (Entry& entry : entries) {
        const bool group = entry.gi || entry.devices.size() > 1;
        if (group) {
            entry.id = groupId(entry.gi ? kGiGroup : static_cast<int>(*entry.kind), entry.number);
            for (const Component* device : entry.devices) {
                m_groups[entry.id].push_back(device->id);
            }
        }
        const Component& first = *entry.devices.front();
        // A number's devices by their names, a running number at the end left off: one lamp
        // may light the left and the right jet ("Left Jet 1", "Right Jet 2" -> "Left Jet,
        // Right Jet").
        QStringList names;
        for (const Component* device : entry.devices) {
            QString name = describe(*device).trimmed();
            static const QRegularExpression runningNumber(QStringLiteral("\\s+\\d+$"));
            if (group) {
                name.remove(runningNumber);
            }
            if (!name.isEmpty() && !names.contains(name)) {
                names << name;
            }
        }
        QString label = entry.gi ? tr("GI string %1 (WPC GI %2): %3")
                                       .arg(entry.number)
                                       .arg(entry.number - 1)
                                       .arg(names.join(QStringLiteral(", ")))
                      : entry.kind ? QStringLiteral("%1 %2 %3")
                                         .arg(numberedKind(*entry.kind))
                                         .arg(entry.number)
                                         .arg(names.join(QStringLiteral(", ")))
                                   : ComponentEditor::componentLabel(first);
        if (group) {
            label += QLatin1Char(' ') + tr("(%1 devices)").arg(entry.devices.size());
        }
        // Where it is: its cell of the grid, or several when its devices are apart.
        QStringList cells;
        std::vector<QPointF> spots;
        bool allPlaced = true;
        for (const Component* device : entry.devices) {
            const std::optional<QPointF> position = placeOf(*device);
            if (!position) {
                allPlaced = false;
                continue;
            }
            ++placedCount;
            const bool known = std::any_of(spots.begin(), spots.end(), [&](const QPointF& p) {
                return std::abs(p.x() - position->x()) < 1e-4 && std::abs(p.y() - position->y()) < 1e-4;
            });
            if (!known) {
                spots.push_back(*position);
                const QString cell = gridCell(*position);
                if (!cells.contains(cell)) {
                    cells << cell;
                }
            }
        }
        if (!cells.isEmpty()) {
            label += QStringLiteral("  ·  ") + cells.join(QStringLiteral(", "));
        }
        const PlayfieldCanvas::Marker marker = markerOf(*m_game, first);
        const QColor tint = entry.gi ? PlayfieldCanvas::giColor(entry.number) : QColor();
        auto* item = new QTreeWidgetItem(m_devices, {label});
        item->setData(0, kIdRole, fromUtf8(entry.id));
        item->setIcon(0, PlayfieldCanvas::markerIcon(marker, tint));
        if (spots.empty()) {
            item->setForeground(0, QColor(0x90, 0x90, 0x90));
            item->setToolTip(0, tr("Not placed yet"));
        } else if (!allPlaced) {
            item->setToolTip(0, tr("Not all of its devices placed yet"));
        }
        const QString number = model::mixesLamps(first.fields)
                                   ? fromUtf8(model::lampText(first.fields))
                                   : QString::number(numberOf(first));
        if (group) {
            for (const Component* device : entry.devices) {
                QString text = describe(*device);
                if (device->kind == model::ComponentKind::Led) {
                    text = tr("LED %1 on its string: %2")
                               .arg(model::intField(device->fields, "ledNumber") + 1)
                               .arg(text);
                } else {
                    text = ComponentEditor::componentLabel(*device);
                }
                if (const std::optional<QPointF> position = placeOf(*device)) {
                    text += QStringLiteral("  ·  ") + gridCell(*position);
                }
                auto* child = new QTreeWidgetItem(item, {text});
                child->setData(0, kIdRole, fromUtf8(device->id));
                child->setIcon(0, PlayfieldCanvas::markerIcon(markerOf(*m_game, *device), tint));
                if (!placeOf(*device)) {
                    child->setForeground(0, QColor(0x90, 0x90, 0x90));
                }
                if (device->id == selected) {
                    current = child;
                }
            }
            // One dot where its devices are together; a dot for each where they are apart.
            for (const Component* device : entry.devices) {
                const std::optional<QPointF> position = placeOf(*device);
                if (!position) {
                    continue;
                }
                const wizard::Point onPicture =
                    wizard::playfieldToImage(m_corners, {position->x(), position->y()});
                // A GI string's bulbs each on their own.
                const bool together = spots.size() == 1 && !entry.gi;
                if (together && !dots.empty() && dots.back().id == entry.id) {
                    continue;
                }
                dots.push_back({together ? entry.id : device->id,
                                entry.gi ? QString::number(model::intField(device->fields, "ledNumber") + 1) : number,
                                onPicture.x, onPicture.y, entry.id,
                                together ? marker : markerOf(*m_game, *device), false, tint});
            }
        } else if (const std::optional<QPointF> position = placeOf(first)) {
            const wizard::Point onPicture =
                wizard::playfieldToImage(m_corners, {position->x(), position->y()});
            dots.push_back({entry.id, number, onPicture.x, onPicture.y, {}, marker});
        }
        if (entry.id == selected) {
            current = item;
        }
    }
    if (current) {
        m_devices->setCurrentItem(current);
    }
    m_canvas->setDots(std::move(dots));
    int devices = 0;
    for (const Entry& entry : entries) {
        devices += static_cast<int>(entry.devices.size());
    }
    m_devices->setToolTip(tr("%1 of %2 placed").arg(placedCount).arg(devices));
}

PlayfieldPage::Picture PlayfieldPage::playfieldPicture(const model::Game& game)
{
    const model::Asset* found = nullptr;
    for (const model::Asset& asset : game.assets()) {
        if (asset.path == runtime::kPlayfieldPicture) {
            found = &asset;
            break;
        }
        if (!found && vpx::isPlayfieldPicture(asset.path)) {
            found = &asset;
        }
    }
    Picture picture;
    if (!found) {
        return picture;
    }
    if (const std::optional<std::string> bytes = project::readAsset(*found)) {
        picture.pixmap.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                    static_cast<uint>(bytes->size()));
    }
    picture.corners =
        wizard::locationCorners(game, found->path).value_or(wizard::uprightCorners());
    return picture;
}

std::optional<QPointF> PlayfieldPage::pointOf(const Component& component,
                                              const wizard::Corners& corners)
{
    const value::Value* position = component.fields.find("playfield");
    const value::Value* x = position && position->isMap() ? position->find("x") : nullptr;
    const value::Value* y = position && position->isMap() ? position->find("y") : nullptr;
    if (!x || !y || !x->toDouble() || !y->toDouble()) {
        return std::nullopt;
    }
    const wizard::Point at = wizard::playfieldToImage(corners, {*x->toDouble(), *y->toDouble()});
    return QPointF(at.x, at.y);
}

PlayfieldCanvas::Marker PlayfieldPage::markerOf(const model::Game& game, const Component& component)
{
    using Marker = PlayfieldCanvas::Marker;
    if (component.kind == ComponentKind::Led && model::textField(component.fields, "ledRole") == "gi") {
        return Marker::Gi;
    }
    const std::optional<vpx::DeviceKind> kind = vpx::deviceKind(component);
    if (!kind) {
        return Marker::Lamp;
    }
    switch (*kind) {
    case vpx::DeviceKind::Lamp:
        return Marker::Lamp;
    case vpx::DeviceKind::Flasher:
        return Marker::Flasher;
    case vpx::DeviceKind::Coil:
        return Marker::Coil;
    case vpx::DeviceKind::Switch:
        break;
    }
    if (component.kind == ComponentKind::MatrixSwitch) {
        const Value* opto = component.fields.find("opto");
        return opto && opto->toBool().value_or(false) ? Marker::Opto : Marker::Switch;
    }
    if (component.kind == ComponentKind::Switch) {
        const Component* board = game.find(model::textField(component.fields, "board"));
        if (board && model::textField(board->fields, "type").rfind("Opto", 0) == 0) {
            return Marker::Opto;
        }
    }
    return Marker::Switch;
}

int64_t PlayfieldPage::numberOf(const Component& component) const
{
    if (component.kind == ComponentKind::Led && model::mixesLamps(component.fields)) {
        return model::firstLamp(component.fields);
    }
    if (component.kind == ComponentKind::Led) {
        if (const std::optional<int64_t> own = runtime::variantNumber(component, m_variant)) {
            return *own;
        }
    }
    return model::intField(component.fields, "number");
}

std::string PlayfieldPage::groupId(int kind, int64_t number)
{
    return "#" + std::to_string(kind) + ":" + std::to_string(number);
}

std::vector<std::string> PlayfieldPage::members(const std::string& id) const
{
    if (const auto it = m_groups.find(id); it != m_groups.end()) {
        return it->second;
    }
    return m_game->find(id) ? std::vector<std::string>{id} : std::vector<std::string>{};
}

bool PlayfieldPage::placed(const std::string& id)
{
    if (const Component* board = m_game->find(id); board && board->kind == ComponentKind::Board) {
        return model::undersidePlacement(*board).has_value();
    }
    const std::vector<std::string> ids = members(id);
    return !ids.empty() && std::all_of(ids.begin(), ids.end(),
                                       [this](const std::string& m) { return m_positions[m].has_value(); });
}

std::string PlayfieldPage::selectedDevice() const
{
    const QTreeWidgetItem* item = m_devices->currentItem();
    return item ? toUtf8(item->data(0, kIdRole).toString()) : std::string();
}

void PlayfieldPage::selectDevice(const std::string& id)
{
    for (int i = 0; i < m_devices->topLevelItemCount(); ++i) {
        QTreeWidgetItem* item = m_devices->topLevelItem(i);
        if (toUtf8(item->data(0, kIdRole).toString()) == id) {
            m_devices->setCurrentItem(item);
            return;
        }
        for (int c = 0; c < item->childCount(); ++c) {
            if (toUtf8(item->child(c)->data(0, kIdRole).toString()) == id) {
                item->setExpanded(true);
                m_devices->setCurrentItem(item->child(c));
                return;
            }
        }
    }
}

void PlayfieldPage::place(const std::string& id, std::optional<QPointF> position)
{
    if (const Component* board = m_game->find(id);
        board && (board->kind == ComponentKind::Board ||
                  (board->kind == ComponentKind::Game && m_show == Show::Boards))) {
        placeBoard(id, position);
        return;
    }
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
    // A number's entry places all of its devices at once: they light one insert.
    const std::vector<std::string> ids = members(id);
    if (ids.empty()) {
        return;
    }
    std::vector<edit::Command> commands;
    for (const std::string& member : ids) {
        m_positions[member] = position;
        commands.push_back(edit::setField(*m_game, member, "playfield", value));
    }
    const std::string current = selectedDevice();
    const text::Message label = text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Place %1"),
                                              model::kindNoun(m_game->find(ids.front())->kind));
    edit::Command command = commands.size() == 1 ? std::move(commands.front())
                                                 : edit::combine(label, std::move(commands));
    // Each placing its own step: not merged as typing into a field is. Still a field's edit, so
    // the page is not built again for it.
    static int placing = 0;
    command.mergeKey = ids.front() + "/playfield/" + std::to_string(++placing);
    command.setLabel(label);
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

void PlayfieldPage::fillBoards(const std::string& selected)
{
    // From below: the picture mirrored, the boards under the playfield in their size, the bus
    // from the master through the boards in the cable's order.
    m_canvas->setMirrored(true);
    m_undersideButton->show();
    // The table the project has for this playfield, to draw the underside from without asking.
    const std::string pictureVariant = vpx::isPlayfieldPicture(m_picture) && m_picture != runtime::kPlayfieldPicture
                                           ? m_picture.substr(std::string(runtime::kVariantFilesFolder).size(),
                                                              m_picture.find('/', std::string(runtime::kVariantFilesFolder).size()) -
                                                                  std::string(runtime::kVariantFilesFolder).size())
                                           : std::string();
    const std::optional<std::filesystem::path> known = knownTable(*m_game, pictureVariant);
    m_knownTable = known ? fromUtf8(io::utf8FromPath(*known)) : QString();
    m_undersideButton->setText(m_knownTable.isEmpty() ? tr("Underside from VPX Table...")
                                                       : tr("Draw Underside"));
    m_undersideButton->setToolTip(
        (m_knownTable.isEmpty() ? QString() : m_knownTable + QStringLiteral("\n")) +
        tr("The playfield from below, its holes and inserts without the art, from a Visual "
           "Pinball X table. Nothing else of the table is taken."));
    // Not the art: the playfield's plywood with its holes and inserts, or plain plywood.
    const std::string undersidePath =
        vpx::undersidePicture(vpx::isPlayfieldPicture(m_picture) ? m_picture : std::string(runtime::kPlayfieldPicture));
    QPixmap underside;
    const auto asset = std::find_if(m_game->assets().begin(), m_game->assets().end(),
                                    [&](const Asset& a) { return a.path == undersidePath; });
    if (asset != m_game->assets().end()) {
        if (const std::optional<std::string> bytes = project::readAsset(*asset)) {
            underside.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                                   static_cast<uint>(bytes->size()));
        }
    }
    const bool hasUnderside = !underside.isNull();
    if (!hasUnderside) {
        const QSize size = m_canvas->picture().isNull() ? QSize(500, 1040) : m_canvas->picture().size();
        underside = QPixmap(size);
        underside.fill(plywoodColor());
    }

    // Beside the playfield, on its right as shown: the cabinet's bottom seen from above and the
    // backbox's back wall seen from the front, at the playfield's scale, and below the backbox
    // the cabinet from the side. The picture is shown mirrored: what is right as shown is left
    // in the picture, so they are drawn left of the playfield there.
    const model::AreaSize field = model::areaSize(*m_game, model::BoardMount::Playfield);
    const model::AreaSize cabinet = model::areaSize(*m_game, model::BoardMount::Cabinet);
    const model::AreaSize backbox = model::areaSize(*m_game, model::BoardMount::Backbox);
    const double pxPerMm = underside.height() / field.heightMm;
    const double gap = 90 * pxPerMm;
    // Room for the walls drawn around the areas, and below the cabinet for its coin door and a
    // bus master outside the machine.
    const double title = 40 * pxPerMm;
    const double below = 170 * pxPerMm;
    const double cabinetW = cabinet.widthMm * pxPerMm;
    const double cabinetH = cabinet.heightMm * pxPerMm;
    const double backboxW = backbox.widthMm * pxPerMm;
    const double backboxH = backbox.heightMm * pxPerMm;
    // The side view below the backbox, as tall as the cabinet's bottom leaves room for.
    const double sideW = backboxW;
    const double sideH = std::max(cabinetH - backboxH - gap, 350 * pxPerMm);
    const double besideW = gap + cabinetW + gap + backboxW + gap;
    const double totalW = besideW + underside.width();
    const double totalH = std::max({static_cast<double>(underside.height()), title + cabinetH + below,
                                    title + backboxH + gap + sideH + gap});
    QPixmap composed(static_cast<int>(std::ceil(totalW)), static_cast<int>(std::ceil(totalH)));
    composed.fill(Qt::transparent);
    {
        QPainter painter(&composed);
        painter.drawPixmap(QPointF(besideW, 0), underside);
    }
    const double tw = composed.width();
    const double th = composed.height();
    // A rectangle placed as shown (x from the left of the shown picture) as fractions of the
    // picture.
    auto shownRect = [&](double x, double y, double w, double h) {
        return QRectF((tw - x - w) / tw, y / th, w / tw, h / th);
    };
    m_layout.active = true;
    m_layout.pxPerMm = pxPerMm;
    m_layout.width = tw;
    m_layout.height = th;
    m_layout.playfield = QRectF(besideW / tw, 0, underside.width() / tw, underside.height() / th);
    auto inComposed = [&](const wizard::Point& p) {
        return wizard::Point{(besideW + p.x * underside.width()) / tw, p.y * underside.height() / th};
    };
    m_layout.corners = {inComposed(m_corners.flipperLeft), inComposed(m_corners.flipperRight),
                        inComposed(m_corners.farRight), inComposed(m_corners.farLeft)};
    const double shownLeft = underside.width() + gap;
    m_layout.cabinet = shownRect(shownLeft, title, cabinetW, cabinetH);
    m_layout.backbox = shownRect(shownLeft + cabinetW + gap, title, backboxW, backboxH);
    const QRectF sideView = shownRect(shownLeft + cabinetW + gap, title + backboxH + gap, sideW, sideH);
    m_canvas->setPicture(composed, true);
    m_canvas->setGrid(m_gridBox->isChecked(), m_layout.corners);
    m_canvas->setMarkerScale(m_layout.playfield.width());
    m_canvas->setAreas({{m_layout.cabinet, tr("Cabinet bottom"), tr("seen from above, the back at the top"),
                         tr("front, coin door"), true},
                        {m_layout.backbox, tr("Backbox"), tr("its back wall, seen from the front"), QString(), false}},
                       sideView);

    const std::vector<const Component*> chain = model::busChain(*m_game);
    const model::BusMaster master = model::busMaster(*m_game);
    auto mountText = [](model::BoardMount mount) {
        switch (mount) {
        case model::BoardMount::Playfield:
            return tr("under the playfield");
        case model::BoardMount::Cabinet:
            return tr("in the cabinet bottom");
        case model::BoardMount::Backbox:
            return tr("in the backbox");
        case model::BoardMount::Unknown:
            break;
        }
        return tr("built in where not set");
    };
    auto outlineOf = [this](model::BoardMount area, const std::vector<std::pair<double, double>>& corners) {
        QPolygonF outline;
        for (const auto& [x, y] : corners) {
            outline << areaPoint(area, x, y);
        }
        return outline;
    };

    std::vector<PlayfieldCanvas::BoardBox> boxes;
    QTreeWidgetItem* current = nullptr;
    int placedCount = 0;
    int mounted = 0;
    int unmounted = 0;
    int suggestions = 0;

    // The bus master first: the machine's ID stands for it.
    const QString masterName = master == model::BusMaster::Cpu   ? tr("PPUC/CPU")
                               : master == model::BusMaster::Usb ? tr("USB-RS485 adapter")
                                                                 : QString();
    const QString masterShort = master == model::BusMaster::Cpu ? tr("CPU") : tr("USB");
    // What the notes say on each board, for its tooltip; the master's, the bus's as a whole.
    std::map<const Component*, QStringList> boardNotes;
    for (const model::BusNote& note : model::busNotes(*m_game)) {
        boardNotes[note.board] << translated(note.text);
    }
    auto detailsOf = [&](const QString& name, const QString& where, std::optional<int> bus,
                         const QStringList& notes) {
        QStringList lines = {QStringLiteral("<b>%1</b>").arg(name.toHtmlEscaped()), where.toHtmlEscaped()};
        if (bus) {
            lines << tr("Place on the RS485 bus: %1").arg(*bus);
        }
        for (const QString& note : notes) {
            lines << note.toHtmlEscaped();
        }
        return lines.join(QStringLiteral("<br>"));
    };
    const model::MasterMount masterMount = model::masterMount(*m_game);
    const model::BoardMount masterArea = model::masterArea(*m_game);
    const std::optional<model::UndersidePlacement> masterAt = model::masterPlacement(*m_game);
    const bool masterPlaced = master != model::BusMaster::Unknown &&
                              masterArea != model::BoardMount::Unknown && masterAt.has_value();
    if (master != model::BusMaster::Unknown) {
        const QString where = masterMount == model::MasterMount::Outside ? tr("outside the machine")
                                                                          : mountText(masterArea);
        auto* item = new QTreeWidgetItem(m_devices, {masterName + QStringLiteral("  ·  ") + where +
                                                     QStringLiteral("  ·  ") + tr("bus master")});
        item->setData(0, kIdRole, fromUtf8(m_game->game().id));
        if (!masterPlaced) {
            item->setForeground(0, QColor(0x90, 0x90, 0x90));
            item->setToolTip(0, masterMount == model::MasterMount::Outside
                                    ? tr("Outside the machine: the bus starts beside the cabinet.")
                                    : tr("Not placed yet: choose it and click where it is, under "
                                         "the playfield, in the cabinet or in the backbox."));
        }
        if (m_game->game().id == selected) {
            current = item;
        }
        if (masterPlaced) {
            const auto [w, h] = model::masterSizeMm(master);
            PlayfieldCanvas::BoardBox box;
            box.id = m_game->game().id;
            box.label = masterShort;
            box.master = true;
            box.details = detailsOf(masterName, mountText(masterArea), std::nullopt, boardNotes[nullptr]);
            box.outline = outlineOf(masterArea, model::outlineIn(*m_game, masterArea, w, h, *masterAt));
            box.centre = areaPoint(masterArea, masterAt->x, masterAt->y);
            boxes.push_back(std::move(box));
        }
    }

    for (const Component* board : m_game->ofKind(ComponentKind::Board)) {
        const Value* isVirtual = board->fields.find("virtual");
        if (isVirtual && isVirtual->toBool().value_or(false)) {
            continue;
        }
        const model::BoardMount mount = model::boardMount(*board);
        const std::optional<int> bus = model::busPosition(*board);
        const QString name = ComponentEditor::componentLabel(*board);
        QString label = name + QStringLiteral("  ·  ") + mountText(mount);
        const model::BoardMount suggested =
            mount == model::BoardMount::Unknown ? model::suggestedMount(*board) : model::BoardMount::Unknown;
        if (suggested != model::BoardMount::Unknown) {
            label += QStringLiteral(" ") + tr("(likely %1)").arg(mountText(suggested));
            ++suggestions;
        }
        if (bus) {
            label += QStringLiteral("  ·  ") + tr("bus %1").arg(*bus);
        }
        auto* item = new QTreeWidgetItem(m_devices, {label});
        item->setData(0, kIdRole, fromUtf8(board->id));
        const std::optional<model::UndersidePlacement> at = model::undersidePlacement(*board);
        if (mount == model::BoardMount::Unknown) {
            ++unmounted;
            item->setForeground(0, QColor(0x90, 0x90, 0x90));
            item->setToolTip(0, tr("Not built in anywhere yet: click where it is, under the "
                                   "playfield, in the cabinet or in the backbox, or set Built in "
                                   "in its form."));
        } else {
            ++mounted;
            if (!at) {
                item->setForeground(0, QColor(0x90, 0x90, 0x90));
                item->setToolTip(0, tr("Not placed yet"));
            }
        }
        if (board->id == selected) {
            current = item;
        }
        if (mount == model::BoardMount::Unknown || !at) {
            continue;
        }
        ++placedCount;
        PlayfieldCanvas::BoardBox box;
        box.id = board->id;
        box.label = QString::number(model::intField(board->fields, "number"));
        box.bus = bus.value_or(0);
        box.details = detailsOf(name, mountText(mount), bus, boardNotes[board]);
        box.outline = outlineOf(mount, model::boardOutline(*m_game, *board, *at));
        box.centre = areaPoint(mount, at->x, at->y);
        if (!chain.empty() && chain.back() == board) {
            const model::BoardHardware* hardware =
                model::boardHardware(model::textField(board->fields, "type"));
            box.badge = hardware ? QString::fromLatin1(hardware->terminationJumper.data(),
                                                       static_cast<qsizetype>(hardware->terminationJumper.size()))
                                 : tr("End");
        }
        boxes.push_back(std::move(box));
    }
    if (current) {
        m_devices->setCurrentItem(current);
    }

    // The bus, from the master through the boards in the cable's order: each at its place; one
    // not placed as a tag in its area (built in nowhere yet: at the playfield's bottom edge), a
    // master outside the machine beside the cabinet's front.
    std::vector<PlayfieldCanvas::BusStop> stops;
    std::map<model::BoardMount, int> waiting;
    auto tagIn = [&](model::BoardMount area) {
        const int n = waiting[area]++;
        if (area == model::BoardMount::Unknown) {
            return areaPoint(model::BoardMount::Playfield, 0.22 + 0.14 * (n % 5), 0.03);
        }
        return areaPoint(area, 0.5, 0.88 - 0.1 * (n % 8));
    };
    if (!chain.empty() && master != model::BusMaster::Unknown) {
        if (masterPlaced) {
            stops.push_back({m_game->game().id, areaPoint(masterArea, masterAt->x, masterAt->y), masterShort, true, {}});
        } else if (masterMount == model::MasterMount::Outside) {
            stops.push_back({m_game->game().id, areaPoint(model::BoardMount::Cabinet, 0.5, -0.1),
                             tr("%1 at the PC").arg(masterShort), false,
                             detailsOf(masterName, tr("outside the machine"), std::nullopt, boardNotes[nullptr])});
        } else {
            stops.push_back({m_game->game().id,
                             masterArea == model::BoardMount::Unknown
                                 ? areaPoint(model::BoardMount::Playfield, 0.5, 0.97)
                                 : tagIn(masterArea),
                             masterShort, false,
                             detailsOf(masterName, tr("Not placed yet"), std::nullopt, boardNotes[nullptr])});
        }
    } else if (!chain.empty()) {
        stops.push_back({std::string(), areaPoint(model::BoardMount::Playfield, 0.5, 0.97), tr("Bus master?"),
                         false, detailsOf(tr("Bus master?"), QString(), std::nullopt, boardNotes[nullptr])});
    }
    for (const Component* board : chain) {
        const model::BoardMount mount = model::boardMount(*board);
        const std::optional<model::UndersidePlacement> at = model::undersidePlacement(*board);
        // Not placed: its number and, in a circle as on a placed one, the bus's order.
        const QString name = tr("%1 (bus %2)")
                                 .arg(model::intField(board->fields, "number"))
                                 .arg(*model::busPosition(*board));
        const QString details = detailsOf(ComponentEditor::componentLabel(*board),
                                          mountText(mount) + QStringLiteral(" · ") + tr("Not placed yet"),
                                          model::busPosition(*board), boardNotes[board]);
        if (mount != model::BoardMount::Unknown && at) {
            stops.push_back({board->id, areaPoint(mount, at->x, at->y), name, true, details});
        } else {
            stops.push_back({board->id, tagIn(mount), name, false, details});
        }
    }

    // The devices placed, pale, to see what the boards are near.
    std::vector<PlayfieldCanvas::Dot> dots;
    for (const Component& component : m_game->components()) {
        if (!vpx::deviceKind(component)) {
            continue;
        }
        if (const std::optional<QPointF> position = m_positions[component.id]) {
            PlayfieldCanvas::Dot dot;
            dot.id = component.id;
            const QPointF onPicture = areaPoint(model::BoardMount::Playfield, position->x(), position->y());
            dot.x = onPicture.x();
            dot.y = onPicture.y();
            dot.marker = markerOf(*m_game, component);
            dot.faded = true;
            dots.push_back(std::move(dot));
        }
    }
    // The cable's corners between the stops, as laid here.
    m_busIds.clear();
    for (const PlayfieldCanvas::BusStop& stop : stops) {
        m_busIds.push_back(stop.id);
    }
    std::vector<QPolygonF> route;
    for (std::size_t i = 0; i + 1 < m_busIds.size(); ++i) {
        QPolygonF corners;
        for (const auto& [x, y] : model::busRoute(*m_game, m_busIds[i], m_busIds[i + 1])) {
            corners << shownToPicture(x, y);
        }
        route.push_back(corners);
    }
    m_canvas->setDots(std::move(dots));
    m_canvas->setBoards(std::move(boxes), std::move(stops));
    m_canvas->setRoute(std::move(route));

    QStringList notes;
    if (!hasUnderside) {
        notes << (m_knownTable.isEmpty()
                      ? tr("No holes and inserts yet: Underside from VPX Table... draws them from "
                           "the table.")
                      : tr("No holes and inserts yet: Draw Underside takes them from %1, the "
                           "project's table.")
                            .arg(QFileInfo(m_knownTable).fileName().toHtmlEscaped()));
    }
    if (placedCount == 0) {
        notes << tr("<b>No board is placed yet.</b> Choose a board and click where it is built "
                    "in: under the playfield, in the cabinet bottom or in the backbox.");
    }
    m_suggestButton->setVisible(suggestions > 0);
    const model::PlayfieldSize size = model::playfieldSize(*m_game);
    notes << (size.standard ? tr("Playfield %1 × %2 mm (a WPC playfield's; set the size on this "
                                 "page if it differs).")
                            : tr("Playfield %1 × %2 mm."))
                 .arg(QLocale().toString(size.widthMm, 'f', 0), QLocale().toString(size.lengthMm, 'f', 0));
    notes << tr("Cabinet bottom %1 × %2 mm, backbox %3 × %4 mm%5.")
                 .arg(QLocale().toString(cabinet.widthMm, 'f', 0), QLocale().toString(cabinet.heightMm, 'f', 0),
                      QLocale().toString(backbox.widthMm, 'f', 0), QLocale().toString(backbox.heightMm, 'f', 0),
                      cabinet.standard || backbox.standard ? tr(" (about a standard cabinet's; set "
                                                                "the sizes on this page)")
                                                           : QString());
    for (const model::BusNote& note : model::busNotes(*m_game)) {
        QString text = translated(note.text).toHtmlEscaped();
        if (note.board) {
            text = QStringLiteral("%1: %2").arg(ComponentEditor::componentLabel(*note.board).toHtmlEscaped(), text);
        }
        notes << (note.important ? QStringLiteral("<b>⚠ %1</b>").arg(text) : text);
    }
    m_busNotes->setText(notes.join(QStringLiteral("<br>")));
    m_busNotes->show();
    m_devices->setToolTip(tr("%1 of %2 boards placed; %3 built in nowhere yet")
                              .arg(placedCount)
                              .arg(mounted)
                              .arg(unmounted));
}

QPointF PlayfieldPage::areaPoint(model::BoardMount area, double x, double y) const
{
    if (area == model::BoardMount::Cabinet || area == model::BoardMount::Backbox) {
        // As seen: x from the left, y up from the front or the bottom; the picture is mirrored.
        const QRectF& rect = area == model::BoardMount::Cabinet ? m_layout.cabinet : m_layout.backbox;
        return {rect.right() - x * rect.width(), rect.bottom() - y * rect.height()};
    }
    const wizard::Point point =
        wizard::playfieldToImage(m_layout.active ? m_layout.corners : m_corners, {x, y});
    return {point.x, point.y};
}

std::optional<std::pair<model::BoardMount, QPointF>> PlayfieldPage::areaAt(const QPointF& point) const
{
    for (const model::BoardMount area : {model::BoardMount::Cabinet, model::BoardMount::Backbox}) {
        const QRectF& rect = area == model::BoardMount::Cabinet ? m_layout.cabinet : m_layout.backbox;
        if (m_layout.active && rect.contains(point)) {
            return std::pair{area, QPointF((rect.right() - point.x()) / rect.width(),
                                           (rect.bottom() - point.y()) / rect.height())};
        }
    }
    const std::optional<wizard::Point> playfield = wizard::imageToPlayfield(
        m_layout.active ? m_layout.corners : m_corners, {point.x(), point.y()});
    // A little over the edge is the edge; farther is beside the playfield.
    if (!playfield || playfield->x < -0.05 || playfield->x > 1.05 || playfield->y < -0.05 ||
        playfield->y > 1.05) {
        return std::nullopt;
    }
    return std::pair{model::BoardMount::Playfield,
                     QPointF(std::clamp(playfield->x, 0.0, 1.0), std::clamp(playfield->y, 0.0, 1.0))};
}

QPointF PlayfieldPage::shownToPicture(double x, double y) const
{
    // Millimetres as shown, from the top left; the picture is mirrored.
    return {(m_layout.width - x * m_layout.pxPerMm) / m_layout.width, y * m_layout.pxPerMm / m_layout.height};
}

QPointF PlayfieldPage::pictureToShown(const QPointF& point) const
{
    return {(m_layout.width - point.x() * m_layout.width) / m_layout.pxPerMm,
            point.y() * m_layout.height / m_layout.pxPerMm};
}

void PlayfieldPage::setBusRoute(int connection, const QPolygonF& corners)
{
    if (connection < 0 || connection + 1 >= static_cast<int>(m_busIds.size()) || !m_layout.active) {
        return;
    }
    std::vector<std::pair<double, double>> points;
    for (const QPointF& corner : corners) {
        const QPointF shown = pictureToShown(corner);
        points.emplace_back(shown.x(), shown.y());
    }
    const std::string& from = m_busIds[static_cast<std::size_t>(connection)];
    const std::string& to = m_busIds[static_cast<std::size_t>(connection) + 1];
    edit::Command command = edit::setField(*m_game, m_game->game().id, "rs485.route",
                                           model::withBusRoute(*m_game, from, to, points));
    static int laying = 0;
    command.mergeKey = "rs485.route/" + std::to_string(++laying);
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Lay the RS485 bus")));
    emitEdit(std::move(command));
    fill();
}

QPointF PlayfieldPage::playfieldPicturePoint(const QPointF& point) const
{
    if (m_show != Show::Boards || !m_layout.active || m_layout.playfield.isEmpty()) {
        return point;
    }
    return {(point.x() - m_layout.playfield.x()) / m_layout.playfield.width(),
            (point.y() - m_layout.playfield.y()) / m_layout.playfield.height()};
}

void PlayfieldPage::takeSuggestedMounts()
{
    std::vector<edit::Command> commands;
    for (const Component* board : m_game->ofKind(ComponentKind::Board)) {
        const Value* isVirtual = board->fields.find("virtual");
        if ((isVirtual && isVirtual->toBool().value_or(false)) ||
            model::boardMount(*board) != model::BoardMount::Unknown) {
            continue;
        }
        const std::string_view mount = model::mountValue(model::suggestedMount(*board));
        if (!mount.empty()) {
            commands.push_back(edit::setField(*m_game, board->id, "mount", Value::plain(std::string(mount))));
        }
    }
    if (commands.empty()) {
        return;
    }
    emitEdit(edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Set where the boards are built in")),
                           std::move(commands)));
    fill();
}

bool PlayfieldPage::setUnderside(const std::string& png)
{
    const std::string path =
        vpx::undersidePicture(vpx::isPlayfieldPicture(m_picture) ? m_picture : std::string(runtime::kPlayfieldPicture));
    if (path.empty()) {
        return false;
    }
    model::Asset asset;
    asset.bytes = std::make_shared<const std::string>(png);
    edit::Command command = edit::setAsset(*m_game, path, std::move(asset));
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Playfield from below")));
    emitEdit(std::move(command));
    fill();
    return true;
}

void PlayfieldPage::placeBoard(const std::string& id, std::optional<QPointF> position)
{
    const Component* component = m_game->find(id);
    const bool isMaster = component && component->kind == ComponentKind::Game;
    if (!component || (!isMaster && component->kind != ComponentKind::Board)) {
        return;
    }
    const char* mountKey = isMaster ? "rs485.masterMount" : "mount";
    const char* placeKey = isMaster ? "rs485.masterPlace" : "underside";
    std::vector<std::pair<std::string, std::optional<Value>>> fields;
    std::optional<Value> value;
    if (position) {
        // Where it is put is where it is built in: under the playfield, in the cabinet, in the
        // backbox. Beside them, nothing.
        const std::optional<std::pair<model::BoardMount, QPointF>> area = areaAt(*position);
        if (!area) {
            fill();
            return;
        }
        const model::BoardMount was = isMaster ? model::masterArea(*m_game) : model::boardMount(*component);
        if (was != area->first) {
            fields.emplace_back(mountKey, Value::plain(std::string(model::mountValue(area->first))));
        }
        model::UndersidePlacement at = model::placementAt(component->fields, placeKey).value_or(model::UndersidePlacement{});
        at.x = std::clamp(area->second.x(), 0.0, 1.0);
        at.y = std::clamp(area->second.y(), 0.0, 1.0);
        value = model::undersideValue(at);
    }
    fields.emplace_back(placeKey, value);
    const text::Message label =
        isMaster ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Place the bus master"))
                 : text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Place %1"),
                                 model::kindNoun(ComponentKind::Board));
    edit::Command command = edit::setFields(*m_game, id, fields);
    static int placing = 0;
    command.mergeKey = id + "/underside/" + std::to_string(++placing);
    command.setLabel(label);
    emitEdit(std::move(command));
    fill();
    selectDevice(id);
}

void PlayfieldPage::turnBoard(const std::string& id, double degrees, bool relative)
{
    const Component* board = m_game->find(id);
    if (!board) {
        return;
    }
    const char* placeKey = board->kind == ComponentKind::Game ? "rs485.masterPlace" : "underside";
    std::optional<model::UndersidePlacement> at = model::placementAt(board->fields, placeKey);
    if (!at) {
        return;
    }
    // Kept between 0 and 360, however often it turns.
    at->rotation = std::fmod(relative ? at->rotation + degrees : degrees, 360.0);
    if (at->rotation < 0) {
        at->rotation += 360.0;
    }
    edit::Command command = edit::setField(*m_game, id, placeKey, model::undersideValue(*at));
    static int turning = 0;
    command.mergeKey = id + "/underside/turn/" + std::to_string(++turning);
    command.setLabel(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Turn %1"),
                                   model::kindNoun(ComponentKind::Board)));
    emitEdit(std::move(command));
    fill();
    selectDevice(id);
}

void PlayfieldPage::emitEdit(edit::Command command)
{
    if (m_handler && !command.isEmpty()) {
        m_handler(std::move(command));
    }
}

} // namespace ppucconfig::app
