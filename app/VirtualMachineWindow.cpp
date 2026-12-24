#include "VirtualMachineWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QToolTip>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <set>
#include <tuple>

#include "BusSession.h"
#include "ComponentEditor.h"
#include "PlayfieldPage.h"
#include "Run.h"
#include "SimulatorSession.h"
#include "Translations.h"
#include "WiringDiagramWindow.h"
#include "model/Lamps.h"
#include "model/Schema.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "runtime/WiringDiagram.h"
#include "text/Message.h"
#include "vpx/TableImport.h"
#include "wizard/PlayfieldDiagram.h"

namespace ppucconfig::app {

using model::Component;
using model::ComponentKind;
using sim::Event;

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

// The colours of the live state, the same in every view: a closed switch blue, an output that
// is on orange, a lamp that is lit amber, a finding red.
const QColor kSwitchOn(0x25, 0x63, 0xeb);
const QColor kOutputOn(0xe8, 0x59, 0x0c);
const QColor kLampOn(0xff, 0xc8, 0x2c);
const QColor kDark(0x5a, 0x5e, 0x66);
const QColor kFinding(0xc0, 0x26, 0x26);
const QColor kGame(0x7c, 0x3a, 0xed);

std::optional<QPointF> positionOf(const Component& component)
{
    const value::Value* position = component.fields.find("playfield");
    if (!position || !position->isMap()) {
        return std::nullopt;
    }
    const value::Value* x = position->find("x");
    const value::Value* y = position->find("y");
    if (!x || !y || !x->toDouble() || !y->toDouble()) {
        return std::nullopt;
    }
    return QPointF(*x->toDouble(), *y->toDouble());
}

bool isSwitch(ComponentKind kind)
{
    return kind == ComponentKind::Switch || kind == ComponentKind::MatrixSwitch;
}

QString roleName(const std::string& role)
{
    if (role == "coil") {
        return VirtualMachineWindow::tr("Coil");
    }
    if (role == "flasher") {
        return VirtualMachineWindow::tr("Flasher");
    }
    if (role == "lamp") {
        return VirtualMachineWindow::tr("Lamp");
    }
    if (role == "motor") {
        return VirtualMachineWindow::tr("Motor");
    }
    if (role == "shaker") {
        return VirtualMachineWindow::tr("Shaker");
    }
    return VirtualMachineWindow::tr("Output");
}

// One line for an event, as the timeline's table and its tooltips say it.
QString describe(const Event& e, const QString& host)
{
    using T = VirtualMachineWindow;
    switch (e.kind) {
    case Event::Kind::Switch:
        return e.on ? T::tr("Switch %1 closed").arg(e.number)
                    : T::tr("Switch %1 opened").arg(e.number);
    case Event::Kind::Output: {
        const QString what = e.number >= 0
            ? QStringLiteral("%1 %2").arg(roleName(e.role)).arg(e.number)
            : T::tr("GPIO %1").arg(e.pin);
        if (e.on) {
            return T::tr("%1 on").arg(what);
        }
        return e.onMs >= 0 ? T::tr("%1 off after %2 ms").arg(what).arg(e.onMs)
                           : T::tr("%1 off").arg(what);
    }
    case Event::Kind::Lamp:
        return e.on ? T::tr("Lamp %1 on").arg(e.number) : T::tr("Lamp %1 off").arg(e.number);
    case Event::Kind::Board:
        return T::tr("Board %1: %2").arg(e.board).arg(fromUtf8(e.what));
    case Event::Kind::Finding:
        return e.topic >= 0
            ? T::tr("Finding: %1 (%2)")
                  .arg(fromUtf8(e.what),
                      fromUtf8(sim::configSetting(e.topic, e.topicIndex, e.key, e.value)))
            : T::tr("Finding: %1").arg(fromUtf8(e.what));
    case Event::Kind::Host:
        return e.on ? T::tr("%1 on the bus").arg(host) : T::tr("%1 left the bus").arg(host);
    }
    return { };
}

QString causeText(const Event& e)
{
    if (e.cause == 0) {
        return { };
    }
    switch (e.origin) {
    case Event::Origin::Board:
        return VirtualMachineWindow::tr("seq %1, on the board").arg(e.cause);
    case Event::Origin::Game:
        return VirtualMachineWindow::tr("seq %1, probably through the game").arg(e.cause);
    case Event::Origin::Unknown:
        break;
    }
    return VirtualMachineWindow::tr("seq %1").arg(e.cause);
}

// Who sent a frame.
QString frameSender(int board, const QString& host)
{
    return board < 0 ? VirtualMachineWindow::tr("the host (%1)").arg(host)
                     : VirtualMachineWindow::tr("board %1").arg(board);
}

// A frame in a few lines, for a tooltip.
QString frameSummary(const sim::Frame& f)
{
    using T = VirtualMachineWindow;
    QString text = T::tr("%1 frame, %2 bytes").arg(fromUtf8(f.type)).arg(f.length);
    text += QStringLiteral("\n")
        + T::tr("%1 s, %2 µs on the wire").arg(f.start, 0, 'f', 6).arg(f.duration * 1e6, 0, 'f', 0);
    if (f.collision) {
        text += QStringLiteral("\n") + T::tr("Collision: two senders at once");
    } else if (!f.crc) {
        text += QStringLiteral("\n") + T::tr("CRC wrong: damaged, or no frame");
    }
    if (!f.info.empty()) {
        text += QStringLiteral("\n") + fromUtf8(f.info);
    }
    return text;
}

// Hex bytes in pairs, eight to a group.
QString groupedHex(const std::string& hex)
{
    QString out;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
        if (i > 0) {
            out += i % 16 == 0 ? QStringLiteral("  ") : QStringLiteral(" ");
        }
        out += fromUtf8(hex.substr(i, 2));
    }
    return out;
}

QColor eventColor(const Event& e)
{
    switch (e.kind) {
    case Event::Kind::Switch:
        return kSwitchOn;
    case Event::Kind::Output:
        return e.role == "lamp" ? kLampOn : kOutputOn;
    case Event::Kind::Lamp:
        return kLampOn;
    case Event::Kind::Finding:
        return kFinding;
    default:
        return kDark;
    }
}

} // namespace

// --- The playfield -------------------------------------------------------------------------

class LivePlayfield : public QWidget {
public:
    explicit LivePlayfield(VirtualMachineWindow* window)
        : QWidget(window)
        , m_window(window)
    {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        m_canvas = new PlayfieldCanvas(this);
        m_canvas->setObjectName(QStringLiteral("livePlayfield"));
        m_canvas->setLive(true);
        m_canvas->setEmptyText(VirtualMachineWindow::tr(
            "No playfield picture: take one on the Playfield page (From VPX Table)."));
        layout->addWidget(m_canvas);
        connect(m_canvas, &PlayfieldCanvas::dotSelected, this, [this](const std::string& id) {
            m_window->select(id);
            m_window->press(id, QApplication::keyboardModifiers() & Qt::ShiftModifier);
        });
        connect(m_canvas, &PlayfieldCanvas::dotHeld, this,
            [this](const std::string& id) { m_window->press(id, true); });
    }

    [[nodiscard]] PlayfieldCanvas* canvas() const { return m_canvas; }

    void rebuild()
    {
        m_base.clear();
        const model::Game* game = m_window->game();
        if (!game) {
            m_canvas->setPicture({ });
            m_canvas->setDots({ });
            return;
        }
        std::string picture;
        for (const model::Asset& asset : game->assets()) {
            if (asset.path == runtime::kPlayfieldPicture) {
                picture = asset.path;
            }
        }
        for (const model::Asset& asset : game->assets()) {
            if (picture.empty() && vpx::isPlayfieldPicture(asset.path)) {
                picture = asset.path;
            }
        }
        QPixmap pixmap;
        for (const model::Asset& asset : game->assets()) {
            if (asset.path == picture) {
                if (const std::optional<std::string> bytes = project::readAsset(asset)) {
                    pixmap.loadFromData(reinterpret_cast<const uchar*>(bytes->data()),
                        static_cast<uint>(bytes->size()));
                }
            }
        }
        m_canvas->setPicture(pixmap, true);
        const wizard::Corners corners
            = (picture.empty() ? std::nullopt : wizard::locationCorners(*game, picture))
                  .value_or(wizard::uprightCorners());
        for (const Component& component : game->components()) {
            const bool live = isSwitch(component.kind) || component.kind == ComponentKind::Output
                || component.kind == ComponentKind::Led;
            if (!live || !game->isActive(component)) {
                continue;
            }
            const std::optional<QPointF> position = positionOf(component);
            if (!position) {
                continue;
            }
            const wizard::Point at
                = wizard::playfieldToImage(corners, { position->x(), position->y() });
            m_base.push_back({ component.id, at.x, at.y, PlayfieldPage::markerOf(*game, component),
                fromUtf8(model::lampText(component.fields)), component.kind });
        }
        update();
    }

    void update()
    {
        std::vector<PlayfieldCanvas::Dot> dots;
        dots.reserve(m_base.size());
        for (const Base& base : m_base) {
            PlayfieldCanvas::Dot dot;
            dot.id = base.id;
            dot.label = base.label;
            dot.x = base.x;
            dot.y = base.y;
            dot.marker = base.marker;
            const bool active = m_window->active(base.id);
            if (isSwitch(base.kind)) {
                dot.color = active ? kSwitchOn : QColor();
            } else if (base.kind == ComponentKind::Led) {
                const std::string colour = m_window->ledColour(base.id);
                // Lit, in its colour at full brightness: a string dimmed for the room still reads
                // as lit, not as a grey dot.
                QColor lit
                    = colour.empty() ? kDark : QColor(QStringLiteral("#") + fromUtf8(colour));
                if (!colour.empty()) {
                    const int top = std::max({ lit.red(), lit.green(), lit.blue(), 1 });
                    lit = QColor(
                        lit.red() * 255 / top, lit.green() * 255 / top, lit.blue() * 255 / top);
                }
                dot.color = lit;
            } else if (base.marker == PlayfieldCanvas::Marker::Coil) {
                dot.color = active ? kOutputOn : kDark;
            } else {
                dot.color = active ? kLampOn : kDark;
            }
            dots.push_back(std::move(dot));
        }
        m_canvas->setDots(std::move(dots));
        m_canvas->setSelected(m_window->selected());
    }

private:
    struct Base {
        std::string id;
        double x = 0;
        double y = 0;
        PlayfieldCanvas::Marker marker = PlayfieldCanvas::Marker::Lamp;
        QString label;
        ComponentKind kind = ComponentKind::Switch;
    };
    VirtualMachineWindow* m_window;
    PlayfieldCanvas* m_canvas = nullptr;
    std::vector<Base> m_base;
};

// --- The wiring ---------------------------------------------------------------------------

class LiveWiringCanvas : public QWidget {
public:
    explicit LiveWiringCanvas(VirtualMachineWindow* window, QWidget* parent)
        : QWidget(parent)
        , m_window(window)
    {
        setObjectName(QStringLiteral("liveWiring"));
        setMouseTracking(true);
        m_clock.start();
        m_fade = new QTimer(this);
        m_fade->setInterval(40);
        connect(m_fade, &QTimer::timeout, this, [this] {
            QWidget::update();
            if (!flashing()) {
                m_fade->stop();
            }
        });
    }

    void setSheets(std::vector<runtime::DiagramSheet> sheets)
    {
        m_sheets = std::move(sheets);
        m_shown.clear();
        m_changed.clear();
        resizeToSheets();
    }

    void zoom(double factor)
    {
        m_scale = std::clamp(m_scale * factor, 1.0, 10.0);
        resizeToSheets();
    }

    [[nodiscard]] const std::vector<runtime::DiagramSheet>& sheets() const { return m_sheets; }

    // What each component shows now, compared with what it showed: one that changed flashes,
    // also while the tab is hidden, so a short coil pulse is seen.
    void refresh()
    {
        const qint64 now = m_clock.elapsed();
        std::set<std::string> seen;
        for (const runtime::DiagramSheet& sheet : m_sheets) {
            for (const runtime::DiagramItem& item : sheet.items) {
                if (item.componentId.empty() || !seen.insert(item.componentId).second) {
                    continue;
                }
                std::string shown;
                if (m_window->active(item.componentId)) {
                    const std::string colour = m_window->ledColour(item.componentId);
                    shown = colour.empty() ? std::string("on") : colour;
                }
                // How often it changed, too: a coil's pulse can begin and end between two
                // looks.
                if (const sim::LiveMap* map = m_window->map(); map && !m_window->timeCursor()) {
                    if (const auto key = map->channelOf(item.componentId)) {
                        if (const sim::Channel* channel = m_window->state().channel(*key)) {
                            shown += "#" + std::to_string(channel->samples.size());
                        }
                    }
                }
                const auto before = m_shown.find(item.componentId);
                if (before != m_shown.end() && before->second != shown) {
                    m_changed[item.componentId] = now;
                }
                m_shown[item.componentId] = shown;
            }
        }
        if (flashing() && !m_fade->isActive()) {
            m_fade->start();
        }
        QWidget::update();
    }

    // How a component is lit in the drawing: its LED colour, or the colour of what it is;
    // invalid when it is not live.
    [[nodiscard]] QColor light(const std::string& componentId) const
    {
        if (!m_window->active(componentId)) {
            return { };
        }
        const std::string led = m_window->ledColour(componentId);
        if (!led.empty()) {
            return QColor(QStringLiteral("#") + QString::fromStdString(led));
        }
        const model::Game* game = m_window->game();
        if (const Component* component = game ? game->find(componentId) : nullptr) {
            if (isSwitch(component->kind)) {
                return kSwitchOn;
            }
            if (component->kind == ComponentKind::Led
                || component->kind == ComponentKind::LedString
                || model::textField(component->fields, "type") == "lamp") {
                return kLampOn;
            }
        }
        return kOutputOn;
    }

    // Whether a component changed a moment ago, and how far its flash has faded (1 fresh).
    [[nodiscard]] double flash(const std::string& componentId) const
    {
        const auto changed = m_changed.find(componentId);
        if (changed == m_changed.end()) {
            return 0;
        }
        const qint64 age = m_clock.elapsed() - changed->second;
        return age >= kFlashMs ? 0 : 1.0 - static_cast<double>(age) / kFlashMs;
    }

    // The component shown at a point of the widget.
    [[nodiscard]] std::string componentAt(const QPointF& point) const
    {
        double offset = 0;
        const QPointF at = point / m_scale;
        for (const runtime::DiagramSheet& sheet : m_sheets) {
            if (at.y() >= offset && at.y() < offset + sheet.height) {
                const QPointF local(at.x(), at.y() - offset);
                std::string found;
                for (const runtime::DiagramItem& item : sheet.items) {
                    if (!item.componentId.empty() && diagramItemArea(item).contains(local)) {
                        found = item.componentId;
                    }
                }
                return found;
            }
            offset += sheet.height + kGap;
        }
        return { };
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().window());
        painter.scale(m_scale, m_scale);
        using Kind = runtime::DiagramItem::Kind;
        for (const runtime::DiagramSheet& sheet : m_sheets) {
            paintDiagramSheet(painter, sheet);
            // What is live, over the drawing: closed, on, lit (an LED in its own colour and
            // brightness); what just changed flashes; the selection in red.
            for (const runtime::DiagramItem& item : sheet.items) {
                if (item.componentId.empty()) {
                    continue;
                }
                const bool selected = item.componentId == m_window->selected();
                const QColor lit = light(item.componentId);
                const double flashed = flash(item.componentId);
                if (!lit.isValid() && !selected && flashed <= 0) {
                    continue;
                }
                const QRectF area = diagramItemArea(item);
                const bool line = item.kind == Kind::Wire || item.kind == Kind::Line;
                if (lit.isValid()) {
                    QColor fill = lit;
                    if (line) {
                        fill.setAlpha(200);
                        painter.setPen(
                            QPen(fill, std::max(1.2, item.width * 4), Qt::SolidLine, Qt::RoundCap));
                        painter.drawLine(QPointF(item.x1, item.y1), QPointF(item.x2, item.y2));
                    } else if (item.kind == Kind::Circle) {
                        painter.setPen(Qt::NoPen);
                        painter.setBrush(fill);
                        const double radius = item.x2 + 0.6;
                        painter.drawEllipse(QPointF(item.x1, item.y1), radius, radius);
                    } else if (item.kind == Kind::Rect) {
                        // The text stays readable over it.
                        fill.setAlpha(150);
                        painter.fillRect(area, fill);
                    }
                }
                if (flashed > 0 && (item.kind == Kind::Rect || item.kind == Kind::Circle)) {
                    QColor ring = palette().color(QPalette::Highlight);
                    ring.setAlphaF(static_cast<float>(flashed));
                    painter.setPen(QPen(ring, 0.4 + flashed));
                    painter.setBrush(Qt::NoBrush);
                    if (item.kind == Kind::Circle) {
                        const double radius = item.x2 + 1.2;
                        painter.drawEllipse(QPointF(item.x1, item.y1), radius, radius);
                    } else {
                        painter.drawRect(area.adjusted(-0.6, -0.6, 0.6, 0.6));
                    }
                }
                if (selected && item.kind == Kind::Rect) {
                    painter.setPen(QPen(kFinding, 0.6));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawRect(area);
                }
            }
            painter.translate(0, sheet.height + kGap);
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        const std::string id = componentAt(event->position());
        if (id.empty()) {
            return;
        }
        m_window->select(id);
        if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier)) {
            m_window->press(id, event->modifiers() & Qt::ShiftModifier);
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        setCursor(
            componentAt(event->position()).empty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
    }

    void wheelEvent(QWheelEvent* event) override
    {
        if (event->modifiers() & Qt::ControlModifier) {
            zoom(event->angleDelta().y() > 0 ? 1.15 : 1 / 1.15);
            event->accept();
            return;
        }
        QWidget::wheelEvent(event);
    }

private:
    void resizeToSheets()
    {
        double width = 0;
        double height = 0;
        for (const runtime::DiagramSheet& sheet : m_sheets) {
            width = std::max(width, sheet.width);
            height += sheet.height + kGap;
        }
        setFixedSize(static_cast<int>(width * m_scale) + 1, static_cast<int>(height * m_scale) + 1);
        QWidget::update();
    }

    [[nodiscard]] bool flashing() const
    {
        const qint64 now = m_clock.elapsed();
        return std::any_of(m_changed.begin(), m_changed.end(),
            [now](const auto& changed) { return now - changed.second < kFlashMs; });
    }

    static constexpr double kGap = 10;
    static constexpr qint64 kFlashMs = 700;
    VirtualMachineWindow* m_window;
    std::vector<runtime::DiagramSheet> m_sheets;
    double m_scale = 3;
    QElapsedTimer m_clock;
    QTimer* m_fade = nullptr;
    // What each component showed ("" dark, "on", or an LED's colour), and when it changed.
    std::map<std::string, std::string> m_shown;
    std::map<std::string, qint64> m_changed;
};

class LiveWiring : public QWidget {
public:
    explicit LiveWiring(VirtualMachineWindow* window)
        : QWidget(window)
        , m_window(window)
    {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* bar = new QHBoxLayout;
        auto* note = new QLabel(VirtualMachineWindow::tr(
            "Click to choose. Alt-click a switch to press it, Alt-Shift-click to hold it. "
            "Ctrl and the wheel zoom."));
        note->setWordWrap(true);
        bar->addWidget(note, 1);
        auto* smaller = new QPushButton(QStringLiteral("−"));
        auto* larger = new QPushButton(QStringLiteral("+"));
        smaller->setAccessibleName(VirtualMachineWindow::tr("Zoom out"));
        larger->setAccessibleName(VirtualMachineWindow::tr("Zoom in"));
        bar->addWidget(smaller);
        bar->addWidget(larger);
        layout->addLayout(bar);
        m_scroll = new QScrollArea(this);
        m_canvas = new LiveWiringCanvas(window, m_scroll);
        m_scroll->setWidget(m_canvas);
        layout->addWidget(m_scroll, 1);
        connect(smaller, &QPushButton::clicked, this, [this] { m_canvas->zoom(1 / 1.25); });
        connect(larger, &QPushButton::clicked, this, [this] { m_canvas->zoom(1.25); });
    }

    void rebuild(const std::string& variantId)
    {
        // The diagram resolves the variant itself, from the project.
        const model::Game* game = m_window->project();
        m_canvas->setSheets(
            game ? runtime::wiringDiagram(*game, variantId) : std::vector<runtime::DiagramSheet>());
    }

    void update() { m_canvas->update(); }
    // After the machine's state changed.
    void refresh() { m_canvas->refresh(); }
    [[nodiscard]] LiveWiringCanvas* canvas() const { return m_canvas; }

private:
    VirtualMachineWindow* m_window;
    QScrollArea* m_scroll = nullptr;
    LiveWiringCanvas* m_canvas = nullptr;
};

// --- The timeline -------------------------------------------------------------------------

// The run as a logic analyser shows it (sigrok's PulseView): one track per signal, grouped by
// board, the whole run kept. The wheel zooms around the mouse, from a microsecond to the whole
// run; dragging, the scroll bar or a sideways wheel scrolls. While the right edge is at the
// present the view follows the run; scrolled back, it stays where it is.
class TimelineCanvas : public QWidget {
public:
    using Key = sim::ChannelKey;

    // What the toolbar shows and hides at once, in every board.
    enum class Category { Switches, Lights, Coils, Bus };

    // What of the chosen window of time is under the mouse: an edge, or the band to move it.
    enum class WindowPart { None, From, To, Band };

    // The bus lanes' group, folded like a board's.
    static constexpr int kBusGroup = -1000;

    struct Row {
        // Bus: one sender's frames on the wire (`board` -1 the host).
        enum class Type { Header, Events, Channel, Bus };
        Type type = Type::Channel;
        int board = -1;
        Key key;
        std::string componentId;
        QString label;
        QString detail;
        // For the order within a board.
        int order = 0;
        Category category = Category::Coils;
        int number = 0;
        // A role's colour for outputs and lamps; an LED draws its own.
        QColor colour;
    };

    static constexpr int kNames = 240;
    // Left of a track's name: a click there sets or clears its breakpoint.
    static constexpr int kGutter = 14;
    static constexpr int kRuler = 26;
    static constexpr int kRowHeight = 20;
    // A microsecond is the simulator's resolution: ten pixels for it at the closest.
    static constexpr double kFinest = 1e-7;

    explicit TimelineCanvas(VirtualMachineWindow* window, QWidget* parent)
        : QWidget(parent)
        , m_window(window)
    {
        setObjectName(QStringLiteral("timelineCanvas"));
        setMinimumHeight(180);
        setMouseTracking(true);
        setFocusPolicy(Qt::WheelFocus);
        setAttribute(Qt::WA_AcceptTouchEvents);
        m_liveWindow.start();
    }

    void setScrollBars(QScrollBar* horizontal, QScrollBar* vertical)
    {
        m_horizontal = horizontal;
        m_vertical = vertical;
        connect(m_horizontal, &QScrollBar::valueChanged, this, [this](int value) {
            const auto [begin, end] = runSpan();
            const double room = std::max(0.0, end - begin - visibleSeconds());
            m_t0 = begin + room * value / static_cast<double>(kSteps);
            setFollowing(value >= m_horizontal->maximum());
            QWidget::update();
        });
        connect(m_vertical, &QScrollBar::valueChanged, this, [this](int value) {
            m_top = value;
            QWidget::update();
        });
    }

    // Called with the follow state whenever it changes.
    void onFollowChanged(std::function<void(bool)> callback)
    {
        m_followChanged = std::move(callback);
    }
    void onViewChanged(std::function<void()> callback) { m_viewChanged = std::move(callback); }

    // New lines arrived, or the project changed.
    void refresh()
    {
        rebuildRows();
        place();
        QWidget::update();
    }

    // A new run: the folds, the kinds shown and the zoom stay as they were.
    void clear()
    {
        m_rowsFor.reset();
        m_t0 = 0;
        m_top = 0;
        setFollowing(true);
        refresh();
    }

    // The view: from when, and how many seconds a pixel is.
    [[nodiscard]] double viewBegin() const { return m_t0; }
    [[nodiscard]] double secondsPerPixel() const { return m_spp; }
    [[nodiscard]] double visibleSeconds() const { return traceWidth() * m_spp; }
    [[nodiscard]] bool following() const { return m_follow; }
    [[nodiscard]] const std::vector<Row>& rows() const { return m_rows; }
    [[nodiscard]] int scrollTop() const { return m_top; }

    // Shows or hides every track of a kind, in every board.
    void setShown(Category category, bool shown)
    {
        if (shown) {
            m_hidden.erase(category);
        } else {
            m_hidden.insert(category);
        }
        save();
        refresh();
    }

    // Which groups are folded and which kinds hidden, kept for each project in the settings:
    // read when the window shows a project, written whenever they change.
    void setProject(const std::string& projectId)
    {
        if (projectId == m_project) {
            return;
        }
        m_project = projectId;
        m_collapsed.clear();
        m_hidden.clear();
        if (!m_project.empty()) {
            QSettings settings;
            for (const QVariant& group : settings.value(settingsKey("folded")).toList()) {
                m_collapsed.insert(group.toInt());
            }
            for (const QVariant& kind : settings.value(settingsKey("hidden")).toList()) {
                m_hidden.insert(static_cast<Category>(kind.toInt()));
            }
        }
        m_rowsFor.reset();
        refresh();
    }
    [[nodiscard]] bool folded(int group) const { return m_collapsed.count(group) > 0; }
    void setFolded(int group, bool folded)
    {
        if (folded) {
            m_collapsed.insert(group);
        } else {
            m_collapsed.erase(group);
        }
        save();
        m_rowsFor.reset();
        refresh();
    }
    [[nodiscard]] bool shown(Category category) const { return !m_hidden.count(category); }

    void setView(double begin, double secondsPerPixel)
    {
        m_spp = std::clamp(secondsPerPixel, kFinest, coarsest());
        m_t0 = begin;
        setFollowing(atEnd());
        place();
        QWidget::update();
    }

    // Breakpoints: a change of one of these tracks pauses the run (see
    // VirtualMachineWindow::checkBreakpoints). They stay for as long as the window is open.
    [[nodiscard]] const std::set<Key>& breakpoints() const { return m_breakpoints; }
    void toggleBreakpoint(const Key& key)
    {
        if (!m_breakpoints.erase(key)) {
            m_breakpoints.insert(key);
        }
        if (m_breakpointsChanged) {
            m_breakpointsChanged();
        }
        QWidget::update();
    }
    void onBreakpointsChanged(std::function<void()> callback)
    {
        m_breakpointsChanged = std::move(callback);
    }
    [[nodiscard]] QString labelOf(const Key& key) const
    {
        for (const Row& row : m_rows) {
            if (row.type == Row::Type::Channel && row.key == key) {
                return row.label;
            }
        }
        return {};
    }

    [[nodiscard]] std::optional<double> heldAt() const { return m_heldAt; }
    // Scrolls so that `t` is in view, a little left of the right edge.
    void showTime(double t)
    {
        const double visible = visibleSeconds();
        if (t >= m_t0 + visible * 0.05 && t <= m_t0 + visible * 0.9) {
            QWidget::update();
            return;
        }
        m_t0 = t - visible * 0.7;
        setFollowing(false);
        place();
        QWidget::update();
    }

    // Paused: the view ends at `at` and stops moving, while the run is still recorded behind
    // it. std::nullopt: live again.
    void hold(std::optional<double> at)
    {
        m_heldAt = at;
        place();
        QWidget::update();
    }

    void setFollowing(bool follow)
    {
        if (follow == m_follow) {
            return;
        }
        m_follow = follow;
        if (m_followChanged) {
            m_followChanged(follow);
        }
        if (follow) {
            place();
            QWidget::update();
        }
    }

    // Zooms by `factor` (above 1: out) keeping the time under x where it is; following, the
    // present stays at the right edge.
    void zoomAt(double x, double factor)
    {
        const double spp = std::clamp(m_spp * factor, kFinest, coarsest());
        if (m_follow) {
            m_spp = spp;
        } else {
            const double at = timeAt(x);
            m_spp = spp;
            m_t0 = at - (x - kNames) * m_spp;
            setFollowing(atEnd());
        }
        place();
        QWidget::update();
    }

    // The whole run in the view.
    void fit()
    {
        const auto [begin, end] = runSpan();
        m_spp = std::clamp((end - begin) / (traceWidth() * 0.97), kFinest, coarsest());
        m_t0 = begin;
        setFollowing(true);
        place();
        QWidget::update();
    }

    void scrollBy(double pixels)
    {
        m_t0 += pixels * m_spp;
        const auto [begin, end] = runSpan();
        m_t0 = std::clamp(m_t0, begin - visibleSeconds() * 0.5, std::max(begin, end));
        setFollowing(atEnd());
        place();
        QWidget::update();
    }

    // Shows a component's track, and an event in the view if it is outside it.
    void reveal(const std::string& componentId, uint64_t seq)
    {
        if (const Event* e = seq ? m_window->state().event(seq) : nullptr) {
            if (e->t < m_t0 || e->t > m_t0 + visibleSeconds()) {
                m_t0 = e->t - visibleSeconds() / 2;
                setFollowing(false);
                place();
            }
        }
        const int index = rowIndex(componentId);
        if (index >= 0 && m_vertical) {
            const int y = rowTop(index);
            const int visible = height() - kRuler;
            if (y < m_top || y + kRowHeight > m_top + visible) {
                m_vertical->setValue(std::max(0, y - visible / 3));
            }
        }
        QWidget::update();
    }

    [[nodiscard]] int rowIndex(const std::string& componentId) const
    {
        if (componentId.empty()) {
            return -1;
        }
        for (std::size_t i = 0; i < m_rows.size(); ++i) {
            if (m_rows[i].componentId == componentId) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    // "1 ms", "200 µs": a duration as the ruler says it.
    static QString duration(double seconds)
    {
        auto text = [](double value, const char* unit) {
            return QStringLiteral("%1 %2").arg(
                QString::number(value, 'g', 3), QString::fromUtf8(unit));
        };
        if (seconds >= 1) {
            return text(seconds, "s");
        }
        if (seconds >= 1e-3) {
            return text(seconds * 1e3, "ms");
        }
        return text(seconds * 1e6, "µs");
    }

    // The ruler's step: 1, 2 or 5 of a power of ten, at least a hundred pixels apart.
    [[nodiscard]] double tickStep() const
    {
        const double wanted = 100 * m_spp;
        const double power = std::pow(10.0, std::floor(std::log10(wanted)));
        for (const double multiple : { 1.0, 2.0, 5.0, 10.0 }) {
            if (multiple * power >= wanted) {
                return multiple * power;
            }
        }
        return 10 * power;
    }

protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::NativeGesture) {
            auto* gesture = static_cast<QNativeGestureEvent*>(event);
            if (gesture->gestureType() == Qt::ZoomNativeGesture) {
                zoomAt(gesture->position().x(), 1.0 / (1.0 + gesture->value()));
                return true;
            }
        }
        return QWidget::event(event);
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        place();
    }

    void wheelEvent(QWheelEvent* event) override
    {
        const QPoint angle = event->angleDelta();
        const QPoint pixels = event->pixelDelta();
        if (event->position().x() < kNames) {
            // Over the names: the tracks up and down.
            if (m_vertical) {
                m_vertical->setValue(m_vertical->value()
                    - (pixels.y() ? pixels.y() : angle.y() / 120 * 3 * kRowHeight));
            }
            event->accept();
            return;
        }
        const bool sideways = std::abs(angle.x()) > std::abs(angle.y())
            || event->modifiers().testFlag(Qt::ShiftModifier);
        if (sideways) {
            const int delta = pixels.x() ? pixels.x()
                : angle.x()              ? angle.x() / 120 * 60
                                         : angle.y() / 120 * 60;
            scrollBy(-delta);
        } else if (angle.y() != 0) {
            // One notch: a factor of the square root of two.
            zoomAt(event->position().x(), std::pow(2.0, -angle.y() / 240.0));
        }
        event->accept();
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        const double middle = kNames + traceWidth() / 2.0;
        switch (event->key()) {
        case Qt::Key_Home:
            fit();
            break;
        case Qt::Key_End:
            setFollowing(true);
            break;
        case Qt::Key_Plus:
        case Qt::Key_Equal:
            zoomAt(middle, 0.5);
            break;
        case Qt::Key_Minus:
            zoomAt(middle, 2.0);
            break;
        case Qt::Key_Left:
            scrollBy(-traceWidth() / 4.0);
            break;
        case Qt::Key_Right:
            scrollBy(traceWidth() / 4.0);
            break;
        case Qt::Key_Escape:
            m_window->setTimeCursor(std::nullopt);
            break;
        default:
            QWidget::keyPressEvent(event);
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        setFocus();
        m_pressed = event->position();
        m_dragged = false;
        m_dragFrom = m_t0;
        m_onRuler = event->position().y() < kRuler && event->position().x() >= kNames;
        // On the chosen window: an edge resizes it, the band on the ruler moves it.
        m_windowDrag = windowPart(event->position());
        m_windowAtPress = m_window->timeWindow();
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const QPointF at = event->position();
        if (!event->buttons()) {
            const WindowPart part = windowPart(at);
            setCursor(part == WindowPart::From || part == WindowPart::To ? Qt::SizeHorCursor
                    : part == WindowPart::Band                         ? Qt::OpenHandCursor
                                                                       : Qt::ArrowCursor);
        }
        if (event->buttons().testFlag(Qt::LeftButton) && m_pressed
            && m_windowDrag != WindowPart::None && m_windowAtPress) {
            const double dx = at.x() - m_pressed->x();
            if (m_dragged || std::abs(dx) > 3) {
                m_dragged = true;
                const bool snap = event->modifiers().testFlag(Qt::ShiftModifier);
                auto [from, to] = *m_windowAtPress;
                if (m_windowDrag == WindowPart::Band) {
                    setCursor(Qt::ClosedHandCursor);
                    const double shift = dx * m_spp;
                    from += shift;
                    to += shift;
                    if (snap) {
                        const double snapped = snapToFrame(from);
                        to += snapped - from;
                        from = snapped;
                    }
                } else {
                    double& edge = m_windowDrag == WindowPart::From ? from : to;
                    edge = timeAt(std::max<double>(kNames, at.x()));
                    if (snap) {
                        edge = snapToFrame(edge);
                    }
                }
                m_choosing = std::make_pair(std::min(from, to), std::max(from, to));
                // The summary follows the drag, now and then.
                if (m_liveWindow.elapsed() > 120) {
                    m_liveWindow.restart();
                    m_window->setTimeWindow(m_choosing);
                }
            }
        } else if (event->buttons().testFlag(Qt::LeftButton) && m_pressed && m_onRuler) {
            // Dragged on the ruler: a window of time.
            const double dx = at.x() - m_pressed->x();
            if (m_dragged || std::abs(dx) > 3) {
                m_dragged = true;
                const double from = timeAt(m_pressed->x());
                const double to = timeAt(std::max<double>(kNames, at.x()));
                m_choosing = std::make_pair(std::min(from, to), std::max(from, to));
            }
        } else if (event->buttons().testFlag(Qt::LeftButton) && m_pressed && at.x() >= kNames) {
            const double dx = at.x() - m_pressed->x();
            if (m_dragged || std::abs(dx) > 3) {
                m_dragged = true;
                m_t0 = m_dragFrom - dx * m_spp;
                setFollowing(atEnd());
                place();
            }
        }
        m_cursor = at.x() >= kNames ? std::optional<double>(at.x()) : std::nullopt;
        m_hoverRow = at.x() < kNames ? rowAt(at.y()) : -1;
        QWidget::update();
        showTip(event);
    }

    // Right-click on a track: its breakpoint.
    void contextMenuEvent(QContextMenuEvent* event) override
    {
        const int index = rowAt(event->pos().y());
        if (index < 0 || m_rows[static_cast<std::size_t>(index)].type != Row::Type::Channel) {
            return;
        }
        const Key key = m_rows[static_cast<std::size_t>(index)].key;
        QMenu menu(this);
        QAction* toggle = menu.addAction(m_breakpoints.count(key)
                ? VirtualMachineWindow::tr("Clear Breakpoint")
                : VirtualMachineWindow::tr("Set Breakpoint: Pause When This Track Changes"));
        QAction* clearAll = nullptr;
        if (!m_breakpoints.empty()) {
            clearAll = menu.addAction(VirtualMachineWindow::tr("Clear All Breakpoints"));
        }
        QAction* chosen = menu.exec(event->globalPos());
        if (chosen == toggle) {
            toggleBreakpoint(key);
        } else if (chosen && chosen == clearAll) {
            m_breakpoints.clear();
            if (m_breakpointsChanged) {
                m_breakpointsChanged();
            }
            QWidget::update();
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        const bool click = !m_dragged;
        const bool ruler = m_onRuler;
        const bool windowDrag = m_windowDrag != WindowPart::None && m_dragged;
        m_pressed.reset();
        m_dragged = false;
        m_onRuler = false;
        m_windowDrag = WindowPart::None;
        if (windowDrag) {
            if (m_choosing) {
                m_window->setTimeWindow(m_choosing);
            }
            m_choosing.reset();
            setCursor(Qt::ArrowCursor);
            QWidget::update();
            return;
        }
        if (ruler) {
            // On the ruler: a click takes the views to that time, a drag chooses a window.
            if (click) {
                m_window->setTimeCursor(timeAt(event->position().x()));
            } else if (m_choosing) {
                m_window->setTimeWindow(m_choosing);
            }
            m_choosing.reset();
            QWidget::update();
            return;
        }
        if (!click) {
            return;
        }
        const int index = rowAt(event->position().y());
        if (index < 0) {
            return;
        }
        const Row& row = m_rows[static_cast<std::size_t>(index)];
        if (row.type == Row::Type::Header) {
            setFolded(row.board, !folded(row.board));
            return;
        }
        if (row.type == Row::Type::Channel && event->position().x() < kGutter) {
            toggleBreakpoint(row.key);
            return;
        }
        uint64_t seq = 0;
        if (event->position().x() >= kNames) {
            seq = eventNear(row, event->position().x());
        }
        if (row.type == Row::Type::Events && seq) {
            const Event* e = m_window->state().event(seq);
            const std::vector<std::string> ids = e && m_window->map()
                ? m_window->map()->componentsOf(*e)
                : std::vector<std::string>();
            m_window->select(ids.empty() ? std::string() : ids.front(), seq);
            return;
        }
        if (row.type == Row::Type::Channel) {
            m_window->select(row.componentId, seq);
        }
        if (row.type == Row::Type::Bus) {
            if (const sim::Frame* frame = frameNear(row, event->position().x())) {
                m_window->selectFrame(frame->start, frame->board);
            }
        }
    }

    void leaveEvent(QEvent* event) override
    {
        m_cursor.reset();
        m_hoverRow = -1;
        QWidget::update();
        QWidget::leaveEvent(event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().base());
        const sim::MachineState& state = m_window->state();
        const double t1 = m_t0 + visibleSeconds();
        const double step = tickStep();
        const QColor grid = palette().color(QPalette::Mid);
        const QColor text = palette().color(QPalette::Text);

        // The grid under everything.
        painter.setPen(QPen(grid, 0, Qt::DotLine));
        for (double t = std::ceil(m_t0 / step) * step; t <= t1; t += step) {
            painter.drawLine(QPointF(x(t), kRuler), QPointF(x(t), height()));
        }

        // The tracks.
        const std::string selected = m_window->selected();
        painter.save();
        const int traceRight = m_heldAt
            ? static_cast<int>(std::clamp(x(runSpan().second) + 1, 0.0, double(width())))
            : width();
        painter.setClipRect(QRect(0, kRuler, traceRight, height() - kRuler));
        for (std::size_t i = 0; i < m_rows.size(); ++i) {
            const Row& row = m_rows[i];
            const int top = kRuler + rowTop(static_cast<int>(i)) - m_top;
            if (top + kRowHeight < kRuler || top > height()) {
                continue;
            }
            const QRect band(0, top, width(), kRowHeight);
            if (row.type == Row::Type::Header) {
                painter.fillRect(band, palette().color(QPalette::AlternateBase));
                painter.setPen(grid);
                painter.drawLine(band.bottomLeft(), band.bottomRight());
                if (m_collapsed.count(row.board)) {
                    if (row.board == kBusGroup) {
                        paintBusActivity(painter, top);
                    } else {
                        paintActivity(painter, row.board, top);
                    }
                }
            } else if (!row.componentId.empty() && row.componentId == selected) {
                painter.fillRect(band, palette().color(QPalette::Highlight).lighter(185));
            }
            if (row.type == Row::Type::Channel) {
                paintChannel(painter, row, top);
            } else if (row.type == Row::Type::Events) {
                paintEvents(painter, top);
            } else if (row.type == Row::Type::Bus) {
                paintBus(painter, row, top);
            }
        }
        paintCauses(painter);
        painter.restore();

        // The names over the left edge of the tracks.
        painter.fillRect(QRect(0, kRuler, kNames, height() - kRuler), palette().window());
        painter.save();
        painter.setClipRect(QRect(0, kRuler, kNames, height() - kRuler));
        QFont small = font();
        small.setPointSizeF(small.pointSizeF() * 0.85);
        for (std::size_t i = 0; i < m_rows.size(); ++i) {
            const Row& row = m_rows[i];
            const int top = kRuler + rowTop(static_cast<int>(i)) - m_top;
            if (top + kRowHeight < kRuler || top > height()) {
                continue;
            }
            QRect box(6, top, kNames - 10, kRowHeight);
            painter.setFont(font());
            painter.setPen(text);
            if (row.type == Row::Type::Header) {
                QFont bold = font();
                bold.setBold(true);
                painter.setFont(bold);
                const QString arrow
                    = m_collapsed.count(row.board) ? QStringLiteral("▸ ") : QStringLiteral("▾ ");
                painter.drawText(box, Qt::AlignVCenter | Qt::AlignLeft,
                    fontMetrics().elidedText(arrow + row.label, Qt::ElideRight, box.width()));
                continue;
            }
            if (!row.componentId.empty() && row.componentId == selected) {
                painter.fillRect(QRect(0, top, kNames, kRowHeight),
                    palette().color(QPalette::Highlight).lighter(185));
            }
            box.setLeft(kGutter + 12);
            if (row.type == Row::Type::Channel) {
                // The breakpoint's place: a faint ring on every track, stronger under the
                // mouse, a red dot when set.
                const bool set = m_breakpoints.count(row.key) > 0;
                const bool hover = static_cast<int>(i) == m_hoverRow;
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing);
                const QColor red(0xd0, 0x30, 0x30);
                if (set) {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(red);
                } else {
                    QColor ring = hover ? red : palette().color(QPalette::Mid);
                    ring.setAlpha(hover ? 200 : 90);
                    painter.setPen(QPen(ring, 1));
                    painter.setBrush(Qt::NoBrush);
                }
                painter.drawEllipse(QPointF(kGutter / 2.0, top + kRowHeight / 2.0), 4.5, 4.5);
                painter.restore();
            }
            painter.fillRect(QRect(kGutter + 4, top + 5, 4, kRowHeight - 10), row.colour);
            const int detailWidth = QFontMetrics(small).horizontalAdvance(row.detail) + 6;
            painter.drawText(box.adjusted(0, 0, -detailWidth, 0), Qt::AlignVCenter | Qt::AlignLeft,
                fontMetrics().elidedText(row.label, Qt::ElideRight, box.width() - detailWidth));
            painter.setFont(small);
            painter.setPen(palette().color(QPalette::PlaceholderText));
            painter.drawText(box, Qt::AlignVCenter | Qt::AlignRight, row.detail);
        }
        painter.restore();
        painter.setPen(grid);
        painter.drawLine(QPointF(kNames, kRuler), QPointF(kNames, height()));

        // The ruler.
        painter.fillRect(QRect(0, 0, width(), kRuler), palette().window());
        painter.setPen(grid);
        painter.drawLine(QPointF(0, kRuler - 0.5), QPointF(width(), kRuler - 0.5));
        painter.setPen(text);
        const int decimals = std::clamp(static_cast<int>(std::ceil(-std::log10(step))), 0, 7);
        for (double t = std::ceil(m_t0 / step) * step; t <= t1; t += step) {
            painter.drawLine(QPointF(x(t), kRuler - 6), QPointF(x(t), kRuler));
            painter.drawText(
                QPointF(x(t) + 3, kRuler - 9), QStringLiteral("%1 s").arg(t, 0, 'f', decimals));
        }
        painter.fillRect(QRect(0, 0, kNames, kRuler - 1), palette().window());
        painter.drawText(QRect(6, 0, kNames - 10, kRuler), Qt::AlignVCenter | Qt::AlignLeft,
            VirtualMachineWindow::tr("%1 per division").arg(duration(step)));

        // The window of time chosen for the bus, and the time the views show.
        const std::optional<std::pair<double, double>> window
            = m_choosing ? m_choosing : m_window->timeWindow();
        if (window) {
            const double left = std::max<double>(kNames, x(window->first));
            const double right = std::min<double>(width(), x(window->second));
            if (right > left) {
                QColor shade = palette().color(QPalette::Highlight);
                shade.setAlpha(35);
                painter.fillRect(QRectF(left, kRuler, right - left, height() - kRuler), shade);
                shade.setAlpha(140);
                painter.fillRect(QRectF(left, kRuler - 7, right - left, 6), shade);
            }
            // The edges, with a handle each on the ruler to take them by.
            const QColor edge = palette().color(QPalette::Highlight);
            for (const double t : { window->first, window->second }) {
                const double at = x(t);
                if (at < kNames || at > width()) {
                    continue;
                }
                painter.setPen(QPen(edge, 1.5));
                painter.drawLine(QPointF(at, kRuler), QPointF(at, height()));
                const QRectF handle(at - 4, 3, 8, kRuler - 6);
                painter.setBrush(edge);
                painter.setPen(QPen(edge.darker(140), 1));
                painter.drawRoundedRect(handle, 2, 2);
                painter.setPen(QPen(palette().color(QPalette::HighlightedText), 1));
                for (const double dx : { -1.5, 1.5 }) {
                    painter.drawLine(QPointF(at + dx, handle.top() + 4),
                        QPointF(at + dx, handle.bottom() - 4));
                }
                painter.setBrush(Qt::NoBrush);
            }
        }
        if (const std::optional<double> at = m_window->timeCursor()) {
            if (*at >= m_t0 && *at <= t1) {
                const QColor mark = palette().color(QPalette::Highlight);
                painter.setPen(QPen(mark, 2));
                painter.drawLine(QPointF(x(*at), kRuler - 8), QPointF(x(*at), height()));
                QPolygonF head;
                head << QPointF(x(*at), kRuler - 1) << QPointF(x(*at) - 6, kRuler - 9)
                     << QPointF(x(*at) + 6, kRuler - 9);
                painter.setBrush(mark);
                painter.drawPolygon(head);
                painter.setBrush(Qt::NoBrush);
            }
        }

        // What is chosen, and where the mouse is.
        if (const Event* chosen
            = m_window->selectedEvent() ? state.event(m_window->selectedEvent()) : nullptr) {
            if (chosen->t >= m_t0 && chosen->t <= t1) {
                painter.setPen(QPen(kFinding, 1.5));
                painter.drawLine(QPointF(x(chosen->t), kRuler), QPointF(x(chosen->t), height()));
            }
        }
        if (m_cursor) {
            const double at = timeAt(*m_cursor);
            painter.setPen(QPen(text, 1, Qt::DashLine));
            painter.drawLine(QPointF(*m_cursor, kRuler), QPointF(*m_cursor, height()));
            const QString label = QStringLiteral("%1 s").arg(at, 0, 'f', std::min(decimals + 2, 7));
            const int w = fontMetrics().horizontalAdvance(label) + 10;
            const QRectF tag(std::min(*m_cursor + 1, width() - w - 1.0), 2, w, kRuler - 5);
            painter.fillRect(tag, text);
            painter.setPen(palette().color(QPalette::Base));
            painter.drawText(tag, Qt::AlignCenter, label);
        }
    }

private:
    static constexpr int kSteps = 100000;

    [[nodiscard]] QString settingsKey(const char* what) const
    {
        return QStringLiteral("virtualMachine/%1/timeline/%2")
            .arg(QString::fromStdString(m_project), QString::fromLatin1(what));
    }

    void save() const
    {
        if (m_project.empty()) {
            return;
        }
        QVariantList folded;
        for (const int group : m_collapsed) {
            folded.push_back(group);
        }
        QVariantList hidden;
        for (const Category kind : m_hidden) {
            hidden.push_back(static_cast<int>(kind));
        }
        QSettings settings;
        settings.setValue(settingsKey("folded"), folded);
        settings.setValue(settingsKey("hidden"), hidden);
    }

    [[nodiscard]] double traceWidth() const { return std::max(1, width() - kNames - 4); }
    [[nodiscard]] double x(double t) const { return kNames + (t - m_t0) / m_spp; }
    [[nodiscard]] double timeAt(double px) const { return m_t0 + (px - kNames) * m_spp; }

    // From when the trace is kept to now.
    [[nodiscard]] std::pair<double, double> runSpan() const
    {
        const sim::MachineState& state = m_window->state();
        const double begin = state.traceBegin();
        const double now = m_heldAt ? std::min(*m_heldAt, state.now()) : state.now();
        return { begin, std::max(now, begin + 1e-3) };
    }
    [[nodiscard]] double coarsest() const
    {
        const auto [begin, end] = runSpan();
        return std::max(0.01, (end - begin) * 1.5 / traceWidth());
    }
    [[nodiscard]] bool atEnd() const
    {
        return m_t0 + visibleSeconds() >= runSpan().second - 2 * m_spp;
    }

    // Following: the present at the right edge (the run from the left while it is shorter
    // than the view). Then the scroll bars.
    void place()
    {
        const auto [begin, end] = runSpan();
        if (m_follow) {
            m_t0 = std::max(begin, end - visibleSeconds() * 0.98);
        }
        if (m_horizontal) {
            const QSignalBlocker block(m_horizontal);
            const double room = end - begin - visibleSeconds();
            m_horizontal->setRange(0, room > 0 ? kSteps : 0);
            m_horizontal->setPageStep(
                room > 0 ? std::max(1, static_cast<int>(kSteps * visibleSeconds() / room)) : 1);
            m_horizontal->setValue(room > 0
                    ? static_cast<int>(std::clamp((m_t0 - begin) / room, 0.0, 1.0) * kSteps)
                    : 0);
        }
        if (m_vertical) {
            const int content = rowTop(static_cast<int>(m_rows.size()));
            const int visible = std::max(1, height() - kRuler);
            const QSignalBlocker block(m_vertical);
            m_vertical->setRange(0, std::max(0, content - visible));
            m_vertical->setPageStep(visible);
            m_top = std::clamp(m_top, 0, m_vertical->maximum());
            m_vertical->setValue(m_top);
        }
        if (m_viewChanged) {
            m_viewChanged();
        }
    }

    [[nodiscard]] int rowTop(int index) const { return index * kRowHeight; }
    [[nodiscard]] int rowAt(double y) const
    {
        if (y < kRuler) {
            return -1;
        }
        const int index = static_cast<int>((y - kRuler + m_top) / kRowHeight);
        return index < static_cast<int>(m_rows.size()) ? index : -1;
    }

    // The tracks: the run's events first, then each board with its switches, outputs, lamps and
    // LEDs. Every signal the project has is a track from the start; one it does not know is one
    // once it was seen doing something.
    void rebuildRows()
    {
        const sim::MachineState& state = m_window->state();
        const sim::LiveMap* map = m_window->map();
        const auto signature = std::make_tuple(map, state.channels().size(),
            state.boards().size(), m_collapsed, m_hidden, state.frameSenders());
        if (m_rowsFor && signature == *m_rowsFor) {
            return;
        }
        m_rowsFor = signature;
        const model::Game* game = m_window->game();
        std::map<int, std::vector<Row>> boards;
        std::set<Key> known;
        auto label = [&](const std::string& id) {
            const Component* component = game && !id.empty() ? game->find(id) : nullptr;
            return component ? ComponentEditor::componentLabel(*component) : QString();
        };
        auto add = [&](const Key& key, int board, const std::string& id, const std::string& role,
                       int number) {
            Row row;
            row.key = key;
            row.board = board;
            row.componentId = id;
            row.number = number;
            const QString name = label(id);
            switch (key.kind) {
            case Key::Kind::Switch:
                row.category = Category::Switches;
                row.order = 0;
                row.colour = kSwitchOn;
                row.label
                    = name.isEmpty() ? VirtualMachineWindow::tr("Switch %1").arg(number) : name;
                row.detail = VirtualMachineWindow::tr("S%1").arg(number);
                break;
            case Key::Kind::Output: {
                const bool coil = role.empty() || role == "coil" || role == "solenoid";
                row.order = coil ? 1 : role == "flasher" ? 2 : role == "lamp" ? 3 : 4;
                row.category
                    = role == "flasher" || role == "lamp" ? Category::Lights : Category::Coils;
                row.colour = coil                         ? kOutputOn
                    : role == "motor" || role == "shaker" ? kGame
                                                          : kLampOn;
                row.label = name.isEmpty() ? VirtualMachineWindow::tr("GPIO %1").arg(key.pin)
                        + QStringLiteral(" ") + fromUtf8(role)
                                           : name;
                row.detail = number >= 0
                    ? QStringLiteral("%1 %2").arg(fromUtf8(role)).arg(number).trimmed()
                    : fromUtf8(role);
                break;
            }
            case Key::Kind::Lamp:
                row.category = Category::Lights;
                row.order = 5;
                row.colour = kLampOn;
                row.label = name.isEmpty() ? VirtualMachineWindow::tr("Lamp %1").arg(number) : name;
                row.detail = VirtualMachineWindow::tr("L%1").arg(number);
                break;
            case Key::Kind::Led:
                row.category = Category::Lights;
                row.order = role == "lamp" ? 6
                    : role == "flasher"    ? 7
                    : role == "gi"         ? 8
                    : role == "segment"    ? 9
                                           : 10;
                row.colour = role == "gi" ? QColor(0xf5, 0xe6, 0xc8) : kLampOn;
                row.label = name.isEmpty()
                    ? VirtualMachineWindow::tr("LED %1 on GPIO %2").arg(key.index).arg(key.pin)
                    : name;
                row.detail = role.empty() ? QStringLiteral("LED") : fromUtf8(role);
                break;
            }
            boards[board].push_back(std::move(row));
            known.insert(key);
        };
        if (map) {
            std::set<Key> seen;
            for (const sim::LiveMap::Track& track : map->tracks()) {
                if (seen.insert(track.key).second) {
                    add(track.key, track.board, track.componentId, track.role, track.number);
                }
            }
        }
        for (const auto& [key, channel] : state.channels()) {
            if (known.count(key)) {
                continue;
            }
            const bool active = std::any_of(channel.samples.begin(), channel.samples.end(),
                [](const sim::Sample& sample) { return sample.value != 0; });
            if (!active && key.kind == Key::Kind::Led) {
                continue;
            }
            add(key, channel.board, std::string(), channel.role,
                key.kind == Key::Kind::Output ? channel.number : key.number);
        }
        for (const auto& [address, board] : state.boards()) {
            boards[address];
        }

        m_rows.clear();
        Row events;
        events.type = Row::Type::Events;
        events.label = VirtualMachineWindow::tr("Boards and bus");
        events.colour = kFinding;
        m_rows.push_back(events);
        if (!m_hidden.count(Category::Bus)) {
            // The wire, a lane for each sender: the host, then the boards.
            std::set<int> senders = state.frameSenders();
            senders.insert(-1);
            for (const auto& [address, board] : state.boards()) {
                senders.insert(address);
            }
            Row header;
            header.type = Row::Type::Header;
            header.board = kBusGroup;
            header.label = VirtualMachineWindow::tr("Bus (%1)").arg(senders.size());
            m_rows.push_back(header);
            if (!m_collapsed.count(kBusGroup)) {
                for (const int sender : senders) {
                    Row lane;
                    lane.type = Row::Type::Bus;
                    lane.board = sender;
                    lane.category = Category::Bus;
                    lane.colour = kGame;
                    lane.label = sender < 0
                        ? VirtualMachineWindow::tr("Host (%1)").arg(m_window->hostName())
                        : VirtualMachineWindow::tr("Board %1").arg(sender);
                    lane.detail = VirtualMachineWindow::tr("frames");
                    m_rows.push_back(lane);
                }
            }
        }
        for (auto& [address, rows] : boards) {
            rows.erase(std::remove_if(rows.begin(), rows.end(),
                           [this](const Row& row) { return m_hidden.count(row.category) > 0; }),
                rows.end());
            std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
                return std::tie(a.order, a.number, a.key) < std::tie(b.order, b.number, b.key);
            });
            Row header;
            header.type = Row::Type::Header;
            header.board = address;
            if (address < 0) {
                header.label = VirtualMachineWindow::tr("Without a board");
            } else {
                const auto running = state.boards().find(address);
                const QString type
                    = running == state.boards().end() ? QString() : fromUtf8(running->second.type);
                const QString name = map ? label(map->boardComponent(address)) : QString();
                header.label = VirtualMachineWindow::tr("Board %1").arg(address);
                for (const QString& part : { type, name }) {
                    if (!part.isEmpty()) {
                        header.label += QStringLiteral(" · ") + part;
                    }
                }
            }
            header.label += QStringLiteral(" (%1)").arg(rows.size());
            m_rows.push_back(header);
            if (!m_collapsed.count(address)) {
                for (Row& row : rows) {
                    m_rows.push_back(std::move(row));
                }
            }
        }
    }

    // The level of a sample, 0 to 1, for its height.
    static double level(const Row& row, const sim::Channel& channel, uint32_t value)
    {
        switch (row.key.kind) {
        case Key::Kind::Output:
            return std::min(1.0, value / static_cast<double>(std::max<uint32_t>(1, channel.range)));
        case Key::Kind::Led: {
            const int top = std::max({ (value >> 16) & 0xff, (value >> 8) & 0xff, value & 0xff });
            // Lit is at least half the height, so a dimmed LED still reads as lit.
            return value ? 0.5 + 0.5 * top / 255.0 : 0.0;
        }
        default:
            return value ? 1.0 : 0.0;
        }
    }

    static QColor colourOf(const Row& row, uint32_t value)
    {
        if (row.key.kind != Key::Kind::Led || value == 0) {
            return row.colour;
        }
        // The LED's colour at full brightness: the height says how bright.
        const int r = static_cast<int>((value >> 16) & 0xff);
        const int g = static_cast<int>((value >> 8) & 0xff);
        const int b = static_cast<int>(value & 0xff);
        const int top = std::max({ r, g, b, 1 });
        return QColor(r * 255 / top, g * 255 / top, b * 255 / top);
    }

    void paintChannel(QPainter& painter, const Row& row, int top) const
    {
        const sim::Channel* channel = m_window->state().channel(row.key);
        if (!channel || channel->samples.empty()) {
            return;
        }
        const auto& samples = channel->samples;
        const double t1 = m_t0 + visibleSeconds();
        const double end = runSpan().second;
        const double high = top + 4;
        const double low = top + kRowHeight - 4;
        auto from = std::upper_bound(samples.begin(), samples.end(), m_t0,
            [](double at, const sim::Sample& sample) { return at < sample.t; });
        if (from != samples.begin()) {
            --from;
        }
        // Changes closer than a pixel: one busy column, as PulseView draws them.
        int busyColumn = std::numeric_limits<int>::min();
        double previousY = -1;
        const QColor edge = palette().color(QPalette::Text);
        for (auto it = from; it != samples.end() && it->t <= t1; ++it) {
            const auto next = std::next(it);
            const double start = std::max(it->t, m_t0);
            const double stop = std::min(next == samples.end() ? end : next->t, t1);
            const double x0 = x(start);
            const double x1 = x(stop);
            const double share = level(row, *channel, it->value);
            const double y = low - share * (low - high);
            if (x1 - x0 < 1 && next != samples.end()) {
                const int column = static_cast<int>(x0);
                if (column != busyColumn) {
                    busyColumn = column;
                    painter.setPen(QPen(colourOf(row, it->value), 1));
                    painter.drawLine(QPointF(column + 0.5, high), QPointF(column + 0.5, low));
                }
                previousY = -1;
                continue;
            }
            if (previousY >= 0 && previousY != y) {
                painter.setPen(QPen(edge, 1));
                painter.drawLine(QPointF(x0, previousY), QPointF(x0, y));
            }
            if (share > 0) {
                QColor fill = colourOf(row, it->value);
                fill.setAlpha(row.key.kind == Key::Kind::Led ? 230 : 110);
                const QRectF lit(x0, y, std::max(1.0, x1 - x0), low - y);
                painter.fillRect(lit, fill);
                if (row.key.kind == Key::Kind::Led) {
                    // Outlined: a white LED on a light background.
                    painter.setPen(QPen(colourOf(row, it->value).darker(170), 1));
                    painter.drawRect(lit);
                }
            }
            // Off is a thin, light baseline; on a raised bar with a firm top.
            painter.setPen(share > 0 ? QPen(colourOf(row, it->value).darker(170), 1.5)
                                     : QPen(palette().color(QPalette::Mid), 1));
            painter.drawLine(QPointF(x0, y), QPointF(std::max(x0 + 1, x1), y));
            previousY = y;
        }
    }

    // A frame's colour: what it is, red when it collided or its CRC failed.
    static QColor frameColour(const sim::Frame& frame)
    {
        if (frame.bad()) {
            return kFinding;
        }
        if (frame.type == "output") {
            return kOutputOn;
        }
        if (frame.type == "switches") {
            return kSwitchOn;
        }
        if (frame.type == "noChange") {
            return QColor(0x94, 0xa3, 0xb8);
        }
        if (frame.type == "config" || frame.type == "configAck" || frame.type == "setup"
            || frame.type == "mapping") {
            return QColor(0x7c, 0x3a, 0xed);
        }
        if (frame.type == "admin") {
            return QColor(0x0d, 0x94, 0x88);
        }
        return kGame;
    }

    // The frames on the wire that may show between two times: a frame is a few milliseconds
    // long at most, so the search starts a little earlier.
    [[nodiscard]] std::pair<std::size_t, std::size_t> framesIn(double from, double to) const
    {
        return sim::framesBetween(m_window->state().frames(), from - 0.01, to);
    }

    // One sender's frames as bars over their time on the wire, as PulseView's RS485 decoder
    // draws them; closer than a pixel, one busy column.
    void paintBus(QPainter& painter, const Row& row, int top) const
    {
        const std::deque<sim::Frame>& frames = m_window->state().frames();
        const auto [first, last] = framesIn(m_t0, m_t0 + visibleSeconds());
        const sim::Frame* chosen = m_window->selectedFrame();
        QFont small = font();
        small.setPointSizeF(small.pointSizeF() * 0.8);
        painter.setFont(small);
        const QFontMetrics metrics(small);
        int busyColumn = std::numeric_limits<int>::min();
        for (std::size_t i = first; i < last; ++i) {
            const sim::Frame& frame = frames[i];
            if (frame.board != row.board) {
                continue;
            }
            const double x0 = x(frame.start);
            const double x1 = x(frame.start + frame.duration);
            if (x1 < kNames) {
                continue;
            }
            const QColor colour = frameColour(frame);
            if (x1 - x0 < 2 && &frame != chosen) {
                const int column = static_cast<int>(x0);
                if (column != busyColumn || frame.bad()) {
                    busyColumn = column;
                    painter.setPen(QPen(colour, 1));
                    painter.drawLine(QPointF(column + 0.5, top + 4),
                        QPointF(column + 0.5, top + kRowHeight - 4));
                }
                continue;
            }
            const QRectF bar(x0, top + 3, std::max(2.0, x1 - x0), kRowHeight - 6);
            QColor fill = colour;
            fill.setAlpha(140);
            painter.fillRect(bar, fill);
            painter.setPen(QPen(&frame == chosen ? palette().color(QPalette::Highlight)
                                                 : colour.darker(150),
                &frame == chosen ? 2.5 : 1));
            painter.drawRect(bar);
            if (bar.width() > 30) {
                QString text = fromUtf8(frame.type);
                if (bar.width() > 160) {
                    text += QStringLiteral(": ") + fromUtf8(m_window->frameText(i).summary);
                }
                painter.setPen(palette().color(QPalette::Text));
                painter.drawText(bar.adjusted(3, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft,
                    metrics.elidedText(text, Qt::ElideRight, static_cast<int>(bar.width()) - 5));
            }
        }
    }

    // The bus folded away: where frames were on the wire, red where one was bad.
    void paintBusActivity(QPainter& painter, int top) const
    {
        const std::deque<sim::Frame>& frames = m_window->state().frames();
        const auto [first, last] = framesIn(m_t0, m_t0 + visibleSeconds());
        std::vector<int> marked(static_cast<std::size_t>(traceWidth()) + 2, 0);
        for (std::size_t i = first; i < last; ++i) {
            const double at = x(frames[i].start) - kNames;
            if (at < 0) {
                continue;
            }
            const auto column = static_cast<std::size_t>(at);
            if (column < marked.size()) {
                marked[column] = std::max(marked[column], frames[i].bad() ? 2 : 1);
            }
        }
        for (std::size_t column = 0; column < marked.size(); ++column) {
            if (marked[column]) {
                painter.setPen(
                    QPen(marked[column] == 2 ? kFinding : palette().color(QPalette::Text), 1));
                painter.drawLine(QPointF(kNames + column + 0.5, top + 6),
                    QPointF(kNames + column + 0.5, top + kRowHeight - 6));
            }
        }
    }

    // What of the chosen window is at a point: an edge, a few pixels either side, at any height;
    // the band on the ruler.
    [[nodiscard]] WindowPart windowPart(const QPointF& at) const
    {
        const std::optional<std::pair<double, double>> window = m_window->timeWindow();
        if (!window || at.x() < kNames) {
            return WindowPart::None;
        }
        const double from = x(window->first);
        const double to = x(window->second);
        if (std::abs(at.x() - from) <= 5 && std::abs(at.x() - from) <= std::abs(at.x() - to)) {
            return WindowPart::From;
        }
        if (std::abs(at.x() - to) <= 5) {
            return WindowPart::To;
        }
        return at.y() < kRuler && at.x() > from && at.x() < to ? WindowPart::Band : WindowPart::None;
    }

    // The start of the frame nearest a time, within ten pixels; the time itself without one.
    [[nodiscard]] double snapToFrame(double t) const
    {
        const std::deque<sim::Frame>& frames = m_window->state().frames();
        const auto [first, last] = sim::framesBetween(frames, t - 10 * m_spp, t + 10 * m_spp);
        double best = t;
        double distance = 10 * m_spp;
        for (std::size_t i = first; i < last; ++i) {
            if (std::abs(frames[i].start - t) < distance) {
                distance = std::abs(frames[i].start - t);
                best = frames[i].start;
            }
        }
        return best;
    }

    // Where a frame is in the run's frames.
    [[nodiscard]] std::optional<std::size_t> indexOfFrame(const sim::Frame& frame) const
    {
        const std::deque<sim::Frame>& frames = m_window->state().frames();
        const auto [first, last] = sim::framesBetween(frames, frame.start, frame.start);
        for (std::size_t i = first; i < last; ++i) {
            if (&frames[i] == &frame) {
                return i;
            }
        }
        return std::nullopt;
    }

    // A sender's frame under x, within a few pixels.
    [[nodiscard]] const sim::Frame* frameNear(const Row& row, double px) const
    {
        const std::deque<sim::Frame>& frames = m_window->state().frames();
        const auto [first, last] = framesIn(timeAt(px - 3), timeAt(px + 3));
        const sim::Frame* best = nullptr;
        double distance = 4;
        for (std::size_t i = first; i < last; ++i) {
            const sim::Frame& frame = frames[i];
            if (frame.board != row.board) {
                continue;
            }
            const double x0 = x(frame.start);
            const double x1 = std::max(x0 + 1, x(frame.start + frame.duration));
            const double d = px < x0 ? x0 - px : px > x1 ? px - x1 : 0;
            if (d < distance) {
                distance = d;
                best = &frame;
            }
        }
        return best;
    }

    // A board folded away: where any of its signals changed.
    void paintActivity(QPainter& painter, int board, int top) const
    {
        const double t1 = m_t0 + visibleSeconds();
        std::vector<bool> marked(static_cast<std::size_t>(traceWidth()) + 2, false);
        painter.setPen(QPen(palette().color(QPalette::Text), 1));
        for (const auto& [key, channel] : m_window->state().channels()) {
            if (channel.board != board) {
                continue;
            }
            auto it = std::lower_bound(channel.samples.begin(), channel.samples.end(), m_t0,
                [](const sim::Sample& sample, double at) { return sample.t < at; });
            for (; it != channel.samples.end() && it->t <= t1; ++it) {
                const auto column = static_cast<std::size_t>(std::max(0.0, x(it->t) - kNames));
                if (column < marked.size() && !marked[column]) {
                    marked[column] = true;
                    painter.drawLine(QPointF(kNames + column + 0.5, top + 6),
                        QPointF(kNames + column + 0.5, top + kRowHeight - 6));
                }
            }
        }
    }

    // Boards starting and stopping, the host, findings: marks on the first track.
    void paintEvents(QPainter& painter, int top) const
    {
        const double t1 = m_t0 + visibleSeconds();
        painter.setRenderHint(QPainter::Antialiasing);
        for (const Event& e : m_window->state().journal()) {
            if (e.t < m_t0 || e.t > t1 || sim::MachineState::channelOf(e)) {
                continue;
            }
            const double at = x(e.t);
            QPolygonF mark;
            mark << QPointF(at, top + kRowHeight - 4) << QPointF(at - 5, top + 4)
                 << QPointF(at + 5, top + 4);
            painter.setPen(QPen(palette().color(QPalette::Text), 1));
            painter.setBrush(e.kind == Event::Kind::Finding ? kFinding
                    : e.kind == Event::Kind::Host           ? kGame
                                                            : kSwitchOn);
            painter.drawPolygon(mark);
        }
        painter.setRenderHint(QPainter::Antialiasing, false);
    }

    [[nodiscard]] int rowOf(const Event& e) const
    {
        const std::optional<Key> key = sim::MachineState::channelOf(e);
        for (std::size_t i = 0; i < m_rows.size(); ++i) {
            const Row& row = m_rows[i];
            if (key ? (row.type == Row::Type::Channel && row.key == *key)
                    : row.type == Row::Type::Events) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    // What followed from what: a solid line where the board fired it itself, dashed where the
    // game probably did. The chain of the event chosen drawn bold.
    void paintCauses(QPainter& painter) const
    {
        const sim::MachineState& state = m_window->state();
        const double t1 = m_t0 + visibleSeconds();
        std::set<uint64_t> chain;
        if (const Event* chosen
            = m_window->selectedEvent() ? state.event(m_window->selectedEvent()) : nullptr) {
            chain.insert(chosen->seq);
            for (const Event* c = chosen; c && c->cause; c = state.event(c->cause)) {
                chain.insert(c->cause);
            }
            for (const Event* effect : state.effectsOf(chosen->seq)) {
                chain.insert(effect->seq);
            }
        }
        painter.setRenderHint(QPainter::Antialiasing);
        for (const Event& e : state.journal()) {
            if (!e.cause || e.t < m_t0 || !e.on) {
                continue;
            }
            const Event* cause = state.event(e.cause);
            if (!cause || cause->t > t1) {
                continue;
            }
            const int from = rowOf(*cause);
            const int to = rowOf(e);
            if (from < 0 || to < 0 || from == to) {
                continue;
            }
            const bool bold = chain.count(e.seq) > 0;
            painter.setPen(QPen(e.origin == Event::Origin::Game ? kGame : kOutputOn, bold ? 2.5 : 1,
                e.origin == Event::Origin::Game ? Qt::DashLine : Qt::SolidLine));
            const double y0 = kRuler + rowTop(from) - m_top + kRowHeight / 2.0;
            const double y1 = kRuler + rowTop(to) - m_top + kRowHeight / 2.0;
            painter.drawLine(QPointF(x(cause->t), y0), QPointF(x(e.t), y1));
        }
        painter.setRenderHint(QPainter::Antialiasing, false);
    }

    // The journal's event on a track nearest to x, within a few pixels.
    [[nodiscard]] uint64_t eventNear(const Row& row, double px) const
    {
        uint64_t best = 0;
        double distance = 6;
        for (const Event& e : m_window->state().journal()) {
            const std::optional<Key> key = sim::MachineState::channelOf(e);
            const bool mine = row.type == Row::Type::Events ? !key : key && *key == row.key;
            if (!mine) {
                continue;
            }
            const double d = std::abs(x(e.t) - px);
            if (d < distance) {
                distance = d;
                best = e.seq;
            }
        }
        return best;
    }

    void showTip(QMouseEvent* event)
    {
        const int index = rowAt(event->position().y());
        if (index >= 0 && !m_dragged && event->position().x() < kGutter
            && m_rows[static_cast<std::size_t>(index)].type == Row::Type::Channel) {
            QToolTip::showText(event->globalPosition().toPoint(),
                m_breakpoints.count(m_rows[static_cast<std::size_t>(index)].key)
                    ? VirtualMachineWindow::tr("Click: clear the breakpoint")
                    : VirtualMachineWindow::tr(
                          "Click: set a breakpoint. When this track changes, the run pauses."),
                this);
            return;
        }
        if (index < 0 || event->position().x() < kNames || m_dragged) {
            QToolTip::hideText();
            return;
        }
        const Row& row = m_rows[static_cast<std::size_t>(index)];
        const double at = timeAt(event->position().x());
        QString tip = QStringLiteral("%1 s").arg(at, 0, 'f', 6);
        if (row.type == Row::Type::Bus) {
            const sim::Frame* frame = frameNear(row, event->position().x());
            if (frame) {
                tip = frameSummary(*frame);
                if (const auto at = indexOfFrame(*frame)) {
                    tip += QStringLiteral("\n") + fromUtf8(m_window->frameText(*at).summary);
                }
            }
            QToolTip::showText(event->globalPosition().toPoint(), tip, this);
            return;
        }
        if (row.type == Row::Type::Channel) {
            tip = row.label + QStringLiteral("\n") + tip;
            if (const std::optional<uint32_t> value = m_window->state().valueAt(row.key, at)) {
                const sim::Channel* channel = m_window->state().channel(row.key);
                QString shown;
                switch (row.key.kind) {
                case Key::Kind::Output:
                    shown = *value == 0 ? VirtualMachineWindow::tr("off")
                                        : VirtualMachineWindow::tr("on, %1 of %2")
                                              .arg(*value)
                                              .arg(channel ? channel->range : 1);
                    break;
                case Key::Kind::Led:
                    shown = *value == 0
                        ? VirtualMachineWindow::tr("dark")
                        : QStringLiteral("#%1").arg(*value, 6, 16, QLatin1Char('0'));
                    break;
                case Key::Kind::Switch:
                    shown = *value ? VirtualMachineWindow::tr("closed")
                                   : VirtualMachineWindow::tr("open");
                    break;
                case Key::Kind::Lamp:
                    shown
                        = *value ? VirtualMachineWindow::tr("on") : VirtualMachineWindow::tr("off");
                    break;
                }
                tip += QStringLiteral("\n") + shown;
            }
        }
        if (const uint64_t seq = eventNear(row, event->position().x())) {
            if (const Event* e = m_window->state().event(seq)) {
                tip += QStringLiteral("\n%1  %2")
                           .arg(e->seq)
                           .arg(describe(*e, m_window->hostName()));
                if (e->cause) {
                    tip += QStringLiteral("\n") + causeText(*e);
                }
            }
        }
        QToolTip::showText(event->globalPosition().toPoint(), tip, this);
    }

    VirtualMachineWindow* m_window;
    QScrollBar* m_horizontal = nullptr;
    QScrollBar* m_vertical = nullptr;
    std::function<void(bool)> m_followChanged;
    std::function<void()> m_viewChanged;
    std::vector<Row> m_rows;
    std::optional<std::tuple<const sim::LiveMap*, std::size_t, std::size_t, std::set<int>,
        std::set<Category>, std::set<int>>>
        m_rowsFor;
    std::set<Category> m_hidden;
    std::set<int> m_collapsed;
    std::string m_project;
    // Five seconds over a thousand pixels to begin with.
    double m_spp = 0.005;
    double m_t0 = 0;
    int m_top = 0;
    bool m_follow = true;
    std::optional<double> m_heldAt;
    std::set<Key> m_breakpoints;
    int m_hoverRow = -1;
    std::function<void()> m_breakpointsChanged;
    std::optional<double> m_cursor;
    std::optional<QPointF> m_pressed;
    bool m_dragged = false;
    double m_dragFrom = 0;
    // A press on the ruler, and the window of time being dragged there.
    bool m_onRuler = false;
    std::optional<std::pair<double, double>> m_choosing;
    // What of the chosen window a press took.
    WindowPart m_windowDrag = WindowPart::None;
    std::optional<std::pair<double, double>> m_windowAtPress;
    QElapsedTimer m_liveWindow;
};

class LiveTimeline : public QWidget {
public:
    explicit LiveTimeline(VirtualMachineWindow* window)
        : QWidget(window)
        , m_window(window)
    {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* bar = new QHBoxLayout;
        m_follow = new QCheckBox(VirtualMachineWindow::tr("Follow the run"));
        m_follow->setObjectName(QStringLiteral("followRun"));
        m_follow->setChecked(true);
        m_follow->setToolTip(VirtualMachineWindow::tr(
            "Keeps the present at the right edge. Scrolling back stops it; scrolling to the "
            "end, or End, starts it again."));
        auto* whole = new QPushButton(VirtualMachineWindow::tr("Whole Run"));
        whole->setObjectName(QStringLiteral("wholeRun"));
        whole->setToolTip(VirtualMachineWindow::tr("Zooms out to the whole run (Home)."));
        auto* in = new QPushButton(QStringLiteral("+"));
        in->setAccessibleName(VirtualMachineWindow::tr("Zoom in"));
        in->setToolTip(VirtualMachineWindow::tr("Zoom in (+)"));
        auto* out = new QPushButton(QStringLiteral("−"));
        out->setAccessibleName(VirtualMachineWindow::tr("Zoom out"));
        out->setToolTip(VirtualMachineWindow::tr("Zoom out (-)"));
        for (QPushButton* button : { in, out }) {
            button->setFixedWidth(button->sizeHint().height() + 8);
        }
        auto* legend = new QLabel(VirtualMachineWindow::tr(
            "Wheel: zoom around the mouse. Drag or Shift-wheel: scroll. A click on a board "
            "folds it. A click on the ring left of a track's name (or a right-click on the track) "
            "sets a breakpoint, a red dot: when the track changes, the run pauses. Lines: fired by the board itself (solid) or probably through the game "
            "(dashed). On the ruler: a click shows the machine at that time in every view "
            "(Esc: live again), a drag chooses a window of time for the bus. Drag the window's "
            "handles to move its edges, its band on the ruler to move it; Shift snaps to "
            "frames."));
        legend->setWordWrap(true);
        bar->addWidget(m_follow);
        bar->addWidget(whole);
        bar->addWidget(in);
        bar->addWidget(out);
        bar->addSpacing(12);
        // Every track of a kind shown or hidden at once, in every board, for as long as the
        // window is open.
        const struct {
            TimelineCanvas::Category category;
            const char* name;
            QString text;
            QString tip;
        } kinds[] = {
            { TimelineCanvas::Category::Switches, "showSwitches",
                VirtualMachineWindow::tr("Switches"),
                VirtualMachineWindow::tr("Shows or hides every switch's track.") },
            { TimelineCanvas::Category::Lights, "showLights", VirtualMachineWindow::tr("Lamps"),
                VirtualMachineWindow::tr("Shows or hides every lamp, flasher, GI and LED track.") },
            { TimelineCanvas::Category::Coils, "showCoils", VirtualMachineWindow::tr("Coils"),
                VirtualMachineWindow::tr(
                    "Shows or hides every coil, motor and other output's track.") },
            { TimelineCanvas::Category::Bus, "showBus", VirtualMachineWindow::tr("Bus"),
                VirtualMachineWindow::tr("Shows or hides the bus: every frame on the wire, a "
                                         "lane for each sender. Hidden, the simulator stops "
                                         "telling the frames.") },
        };
        for (const auto& kind : kinds) {
            auto* box = new QCheckBox(kind.text);
            box->setObjectName(QString::fromLatin1(kind.name));
            box->setToolTip(kind.tip);
            box->setChecked(true);
            const TimelineCanvas::Category category = kind.category;
            m_kinds[category] = box;
            connect(box, &QCheckBox::toggled, this, [this, category](bool shown) {
                m_canvas->setShown(category, shown);
                if (category == TimelineCanvas::Category::Bus) {
                    m_window->session()->showFrames(shown);
                }
            });
            bar->addWidget(box);
        }
        bar->addStretch(1);
        layout->addLayout(bar);
        layout->addWidget(legend);

        auto* split = new QSplitter(Qt::Vertical, this);
        auto* view = new QWidget(split);
        auto* grid = new QGridLayout(view);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(0);
        m_canvas = new TimelineCanvas(window, view);
        auto* horizontal = new QScrollBar(Qt::Horizontal, view);
        horizontal->setObjectName(QStringLiteral("timelineScroll"));
        auto* vertical = new QScrollBar(Qt::Vertical, view);
        grid->addWidget(m_canvas, 0, 0);
        grid->addWidget(vertical, 0, 1);
        grid->addWidget(horizontal, 1, 0);
        m_canvas->setScrollBars(horizontal, vertical);

        m_bottom = new QTabWidget(split);
        m_bottom->setObjectName(QStringLiteral("timelineBottom"));
        m_table = new QTreeWidget(m_bottom);
        m_table->setObjectName(QStringLiteral("journal"));
        m_table->setRootIsDecorated(false);
        m_table->setUniformRowHeights(true);
        m_table->setHeaderLabels(
            { VirtualMachineWindow::tr("seq"), VirtualMachineWindow::tr("Time"),
                VirtualMachineWindow::tr("Board · pin"), VirtualMachineWindow::tr("No."),
                VirtualMachineWindow::tr("Event"), VirtualMachineWindow::tr("Cause") });
        m_table->header()->setSectionResizeMode(4, QHeaderView::Stretch);
        m_bottom->addTab(m_table, VirtualMachineWindow::tr("Events"));
        m_bottom->addTab(busPanel(), VirtualMachineWindow::tr("Bus in a Window"));
        split->addWidget(view);
        split->addWidget(m_bottom);
        split->setChildrenCollapsible(false);
        split->setStretchFactor(0, 3);
        split->setStretchFactor(1, 2);
        split->setSizes({ 500, 340 });
        layout->addWidget(split, 1);

        m_canvas->onFollowChanged([this](bool follow) {
            const QSignalBlocker block(m_follow);
            m_follow->setChecked(follow);
        });
        connect(m_follow, &QCheckBox::toggled, this,
            [this](bool follow) { m_canvas->setFollowing(follow); });
        connect(whole, &QPushButton::clicked, this, [this] { m_canvas->fit(); });
        connect(in, &QPushButton::clicked, this, [this] {
            m_canvas->zoomAt(TimelineCanvas::kNames
                    + m_canvas->visibleSeconds() / m_canvas->secondsPerPixel() / 2,
                0.5);
        });
        connect(out, &QPushButton::clicked, this, [this] {
            m_canvas->zoomAt(TimelineCanvas::kNames
                    + m_canvas->visibleSeconds() / m_canvas->secondsPerPixel() / 2,
                2.0);
        });
        const auto choose = [this](QTreeWidgetItem* item) {
            const uint64_t seq = item->data(0, Qt::UserRole).toULongLong();
            const Event* e = m_window->state().event(seq);
            const std::vector<std::string> ids = e && m_window->map()
                ? m_window->map()->componentsOf(*e)
                : std::vector<std::string>();
            m_window->select(ids.empty() ? std::string() : ids.front(), seq);
        };
        connect(m_table, &QTreeWidget::itemClicked, this, choose);
        // The arrow keys choose too. Only with the focus in the list: refilling it moves the
        // current item as well, and that must not change what is chosen.
        connect(m_table, &QTreeWidget::currentItemChanged, this,
            [this, choose](QTreeWidgetItem* item) {
                if (item && m_table->hasFocus()) {
                    choose(item);
                }
            });
    }

    void clear()
    {
        m_table->clear();
        m_last = 0;
        m_canvas->clear();
        showBusWindow();
    }

    // The bus in the chosen window of time: its figures, what it carried by sender and type,
    // what went wrong; and the frames themselves.
    void showBusWindow()
    {
        using T = VirtualMachineWindow;
        m_summedAt = m_window->state().now();
        m_busClock.restart();
        m_busFrames->clear();
        m_busKinds->clear();
        m_busFigures->clear();
        const std::optional<std::pair<double, double>> window = m_window->timeWindow();
        for (QWidget* w : std::initializer_list<QWidget*> {
                 m_exportCsv, m_exportJson, m_clearWindow, m_from, m_to }) {
            w->setEnabled(window.has_value());
        }
        {
            const QSignalBlocker blockFrom(m_from);
            const QSignalBlocker blockTo(m_to);
            m_from->setValue(window ? window->first : 0);
            m_to->setValue(window ? window->second : 0);
        }
        if (!window) {
            m_busHeadline->setText(T::tr("No window chosen. Drag on the timeline's ruler, or "
                                         "take the visible part."));
            m_busNote->clear();
            return;
        }
        const sim::BusSummary bus = m_window->busSummary();
        const QString host = m_window->hostName();
        m_busHeadline->setText(T::tr("<b>%1</b>: %2 frames, %3 bytes, wire %4 % busy")
                .arg(TimelineCanvas::duration(bus.to - bus.from))
                .arg(bus.frames)
                .arg(bus.bytes)
                .arg(bus.wireLoad * 100, 0, 'f', 1));
        // Figures, a row each; what went wrong in red when it happened.
        auto figure = [&](const QString& what, const QString& value, bool bad = false) {
            auto* item = new QTreeWidgetItem(m_busFigures, { what, value });
            item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            if (bad) {
                item->setForeground(0, kFinding);
                item->setForeground(1, kFinding);
            }
        };
        auto range = [](double least, double mean, double most, const char* unit, int digits) {
            return QStringLiteral("%1 / %2 / %3 %4")
                .arg(least, 0, 'f', digits)
                .arg(mean, 0, 'f', digits)
                .arg(most, 0, 'f', digits)
                .arg(QString::fromUtf8(unit));
        };
        figure(T::tr("Collisions"), QString::number(bus.collisions), bus.collisions > 0);
        figure(T::tr("Damaged frames (CRC wrong)"), QString::number(bus.crcErrors),
            bus.crcErrors > 0);
        figure(T::tr("Noise (bytes that are no frame)"), QString::number(bus.noise), bus.noise > 0);
        figure(T::tr("Host cycles (least / mean / most)"),
            bus.cycles ? range(bus.cycleMinMs, bus.cycleAvgMs, bus.cycleMaxMs, "ms", 2)
                       : QStringLiteral("–"));
        figure(T::tr("Switch chain (least / mean / most)"),
            bus.chains ? range(bus.chainMinUs, bus.chainAvgUs, bus.chainMaxUs, "µs", 0)
                       : QStringLiteral("–"));
        figure(T::tr("Longest pause"),
            T::tr("%1 at %2 s")
                .arg(TimelineCanvas::duration(bus.longestGap))
                .arg(bus.longestGapAt, 0, 'f', 6));
        figure(T::tr("Pauses over 10 ms"), QString::number(bus.longGaps), bus.longGaps > 0);
        if (bus.framesMissed > 0) {
            // The simulator does not wait for a reader that is behind: the bus ran on, and
            // these frames are missing from the view only. Its pauses and cycles are then
            // the view's, not the bus's.
            figure(T::tr("Frames the view missed (the computer was busy)"),
                QString::number(bus.framesMissed), true);
        }
        for (const sim::BusSummary::Kind& kind : bus.kinds) {
            auto* item = new QTreeWidgetItem(m_busKinds,
                { frameSender(kind.board, host), fromUtf8(kind.type), QString::number(kind.frames),
                    QString::number(kind.bytes) });
            item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
            item->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
            if (kind.type == "collision" || kind.type == "noise") {
                item->setForeground(1, kFinding);
            }
        }
        for (QTreeWidget* tree : { m_busFigures, m_busKinds }) {
            for (int c = 0; c < tree->columnCount(); ++c) {
                tree->resizeColumnToContents(c);
            }
        }

        updateSenderBoxes(host);
        const std::deque<sim::Frame>& frames = m_window->state().frames();
        const auto [first, last] = sim::framesBetween(frames, window->first, window->second);
        std::size_t matching = 0;
        QList<QTreeWidgetItem*> items;
        for (std::size_t i = first; i < last; ++i) {
            const sim::Frame& f = frames[i];
            if (m_hiddenSenders.count(f.board)) {
                continue;
            }
            if (++matching > kFramesListed) {
                continue;
            }
            const sim::FrameText said = m_window->frameText(i);
            auto* item = new QTreeWidgetItem({ QStringLiteral("%1").arg(f.start, 0, 'f', 6),
                QString::number(f.duration * 1e6, 'f', 0), frameSender(f.board, host),
                fromUtf8(f.type), QString::number(f.length),
                f.collision ? T::tr("collision") : f.crc ? T::tr("ok") : T::tr("wrong"),
                fromUtf8(said.summary), groupedHex(f.hex) });
            QString whole;
            for (const std::string& line : said.lines) {
                whole += (whole.isEmpty() ? QString() : QStringLiteral("\n")) + fromUtf8(line);
            }
            item->setToolTip(6, whole);
            item->setData(0, Qt::UserRole, f.start);
            item->setData(1, Qt::UserRole, f.board);
            if (f.bad()) {
                item->setForeground(5, kFinding);
            }
            items.push_back(item);
        }
        m_busFrames->addTopLevelItems(items);
        for (int c = 0; c < 6; ++c) {
            m_busFrames->resizeColumnToContents(c);
        }
        const std::size_t shown = std::min<std::size_t>(matching, kFramesListed);
        m_busNote->setText(matching > shown
                ? T::tr("The first %1 of %2 frames; the export has them all.")
                      .arg(shown)
                      .arg(matching)
                : QString());
    }

    // A check box for every sender seen on the bus in this run, in the order of the timeline:
    // the host, then the boards.
    void updateSenderBoxes(const QString& host)
    {
        for (const int sender : m_window->state().frameSenders()) {
            if (m_senderBoxes.count(sender)) {
                continue;
            }
            auto* box = new QCheckBox(frameSender(sender, host));
            box->setChecked(!m_hiddenSenders.count(sender));
            connect(box, &QCheckBox::toggled, this, [this, sender](bool on) {
                if (on) {
                    m_hiddenSenders.erase(sender);
                } else {
                    m_hiddenSenders.insert(sender);
                }
                showBusWindow();
            });
            m_senderBoxes[sender] = box;
            // Before the stretch, in the order of the senders.
            int at = 1;
            for (const auto& [other, otherBox] : m_senderBoxes) {
                if (other == sender) {
                    break;
                }
                ++at;
            }
            m_senderBar->insertWidget(at, box);
        }
    }

    void update()
    {
        m_canvas->refresh();
        // A window still filling: summed up again, now and then.
        if (const auto window = m_window->timeWindow();
            window && window->second > m_summedAt && m_busClock.elapsed() > 500) {
            showBusWindow();
        }
        const sim::MachineState& state = m_window->state();
        for (const Event& e : state.journal()) {
            if (e.seq <= m_last) {
                continue;
            }
            m_last = e.seq;
            QString where;
            if (e.board >= 0) {
                where = e.pin >= 0
                    ? VirtualMachineWindow::tr("Board %1 · GPIO %2").arg(e.board).arg(e.pin)
                    : e.position >= 0
                    ? VirtualMachineWindow::tr("Board %1 · matrix %2").arg(e.board).arg(e.position)
                    : VirtualMachineWindow::tr("Board %1").arg(e.board);
            }
            auto* item = new QTreeWidgetItem({ QString::number(e.seq),
                QStringLiteral("%1 s").arg(e.t, 0, 'f', 4), where,
                e.number >= 0 ? QString::number(e.number) : QString(),
                describe(e, m_window->hostName()), causeText(e) });
            item->setData(0, Qt::UserRole, QVariant::fromValue<qulonglong>(e.seq));
            item->setForeground(4, eventColor(e).darker(130));
            m_table->addTopLevelItem(item);
        }
        while (m_table->topLevelItemCount() > 2000) {
            delete m_table->takeTopLevelItem(0);
        }
        if (m_canvas->following() && !m_window->selectedEvent()) {
            m_table->scrollToBottom();
        }
    }

    void reveal(const std::string& componentId, uint64_t seq)
    {
        m_canvas->reveal(componentId, seq);
    }

    // The project shown: its folds and the kinds it hides, as last left.
    void setProject(const std::string& projectId)
    {
        m_canvas->setProject(projectId);
        for (const auto& [category, box] : m_kinds) {
            const QSignalBlocker block(box);
            box->setChecked(m_canvas->shown(category));
        }
        m_window->session()->showFrames(m_canvas->shown(TimelineCanvas::Category::Bus));
    }

    [[nodiscard]] QTreeWidget* table() const { return m_table; }
    [[nodiscard]] TimelineCanvas* canvas() const { return m_canvas; }

private:
    static constexpr std::size_t kFramesListed = 5000;

    QWidget* busPanel()
    {
        using T = VirtualMachineWindow;
        auto* panel = new QWidget(m_bottom);
        auto* layout = new QVBoxLayout(panel);
        layout->setContentsMargins(4, 4, 4, 4);
        auto* split = new QSplitter(Qt::Horizontal, panel);
        split->setChildrenCollapsible(false);

        // Left, the window: its edges, its figures, what it carried.
        auto* left = new QWidget(split);
        auto* column = new QVBoxLayout(left);
        column->setContentsMargins(0, 0, 0, 0);
        auto* edges = new QHBoxLayout;
        for (QDoubleSpinBox** box : { &m_from, &m_to }) {
            *box = new QDoubleSpinBox(left);
            (*box)->setDecimals(6);
            (*box)->setRange(0, 1e6);
            (*box)->setSingleStep(0.001);
            (*box)->setSuffix(QStringLiteral(" s"));
            (*box)->setKeyboardTracking(false);
            connect(*box, &QDoubleSpinBox::valueChanged, this, [this](double) {
                m_window->setTimeWindow(std::make_pair(m_from->value(), m_to->value()));
            });
        }
        m_from->setObjectName(QStringLiteral("busWindowFrom"));
        m_to->setObjectName(QStringLiteral("busWindowTo"));
        m_from->setAccessibleName(T::tr("From"));
        m_to->setAccessibleName(T::tr("To"));
        edges->addWidget(new QLabel(T::tr("From")));
        edges->addWidget(m_from);
        edges->addWidget(new QLabel(T::tr("to")));
        edges->addWidget(m_to);
        edges->addStretch(1);
        column->addLayout(edges);
        auto* buttons = new QHBoxLayout;
        auto* visible = new QPushButton(T::tr("Visible Part"));
        visible->setObjectName(QStringLiteral("busVisiblePart"));
        visible->setToolTip(T::tr("Sums up the part of the run the timeline shows."));
        m_clearWindow = new QPushButton(T::tr("Clear"));
        m_exportCsv = new QPushButton(T::tr("Export CSV..."));
        m_exportCsv->setObjectName(QStringLiteral("busExportCsv"));
        m_exportJson = new QPushButton(T::tr("Export JSON..."));
        m_exportJson->setObjectName(QStringLiteral("busExportJson"));
        for (QPushButton* button : { visible, m_clearWindow, m_exportCsv, m_exportJson }) {
            buttons->addWidget(button);
        }
        buttons->addStretch(1);
        column->addLayout(buttons);
        m_busHeadline = new QLabel(left);
        m_busHeadline->setObjectName(QStringLiteral("busSummary"));
        m_busHeadline->setTextFormat(Qt::RichText);
        m_busHeadline->setWordWrap(true);
        column->addWidget(m_busHeadline);
        m_busFigures = new QTreeWidget(left);
        m_busFigures->setObjectName(QStringLiteral("busFigures"));
        m_busFigures->setRootIsDecorated(false);
        m_busFigures->setHeaderLabels({ T::tr("Figure"), T::tr("Value") });
        m_busFigures->setMinimumHeight(150);
        column->addWidget(m_busFigures, 2);
        m_busKinds = new QTreeWidget(left);
        m_busKinds->setObjectName(QStringLiteral("busKinds"));
        m_busKinds->setRootIsDecorated(false);
        m_busKinds->setHeaderLabels(
            { T::tr("Sender"), T::tr("Type"), T::tr("Frames"), T::tr("Bytes") });
        m_busKinds->setSortingEnabled(true);
        column->addWidget(m_busKinds, 3);
        split->addWidget(left);

        // Right, the window's frames; a click chooses one, the details decode it.
        auto* right = new QWidget(split);
        auto* list = new QVBoxLayout(right);
        list->setContentsMargins(0, 0, 0, 0);
        m_busFrames = new QTreeWidget(right);
        m_busFrames->setObjectName(QStringLiteral("busFrames"));
        m_busFrames->setRootIsDecorated(false);
        m_busFrames->setUniformRowHeights(true);
        m_busFrames->setHeaderLabels({ T::tr("Start (s)"), T::tr("µs"), T::tr("Sender"),
            T::tr("Type"), T::tr("Bytes"), T::tr("CRC"), T::tr("What it says"), T::tr("Bytes") });
        m_busFrames->header()->setSectionResizeMode(6, QHeaderView::Interactive);
        m_busFrames->setColumnWidth(6, 420);
        m_busNote = new QLabel(right);
        m_senderBar = new QHBoxLayout;
        m_senderBar->addWidget(new QLabel(T::tr("Senders:"), right));
        m_senderBar->addStretch(1);
        list->addLayout(m_senderBar);
        list->addWidget(m_busFrames, 1);
        list->addWidget(m_busNote);
        split->addWidget(right);
        split->setStretchFactor(0, 2);
        split->setStretchFactor(1, 3);
        split->setSizes({ 420, 700 });
        layout->addWidget(split, 1);

        m_busClock.start();
        connect(visible, &QPushButton::clicked, this, [this] {
            const double begin = m_canvas->viewBegin();
            m_window->setTimeWindow(std::make_pair(begin, begin + m_canvas->visibleSeconds()));
        });
        connect(m_clearWindow, &QPushButton::clicked, this,
            [this] { m_window->setTimeWindow(std::nullopt); });
        connect(m_exportCsv, &QPushButton::clicked, this, [this] { exportFrames(false); });
        connect(m_exportJson, &QPushButton::clicked, this, [this] { exportFrames(true); });
        const auto choose = [this](QTreeWidgetItem* item) {
            m_window->selectFrame(
                item->data(0, Qt::UserRole).toDouble(), item->data(1, Qt::UserRole).toInt());
        };
        connect(m_busFrames, &QTreeWidget::itemClicked, this, choose);
        // The arrow keys choose too, with the focus in the list (see the events list).
        connect(m_busFrames, &QTreeWidget::currentItemChanged, this,
            [this, choose](QTreeWidgetItem* item) {
                if (item && m_busFrames->hasFocus()) {
                    choose(item);
                }
            });
        return panel;
    }

    void exportFrames(bool json)
    {
        const std::optional<std::pair<double, double>> window = m_window->timeWindow();
        if (!window) {
            return;
        }
        const QString path
            = QFileDialog::getSaveFileName(this, VirtualMachineWindow::tr("Export the Frames"),
                QStringLiteral("frames-%1-%2.%3")
                    .arg(window->first, 0, 'f', 3)
                    .arg(window->second, 0, 'f', 3)
                    .arg(json ? QStringLiteral("json") : QStringLiteral("csv")),
                json ? VirtualMachineWindow::tr("JSON (*.json)")
                     : VirtualMachineWindow::tr("CSV (*.csv)"));
        if (path.isEmpty()) {
            return;
        }
        const std::deque<sim::Frame>& frames = m_window->state().frames();
        const std::string text = json ? sim::framesJson(frames, window->first, window->second)
                                      : sim::framesCsv(frames, window->first, window->second);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)
            || file.write(text.data(), static_cast<qint64>(text.size()))
                != static_cast<qint64>(text.size())) {
            QMessageBox::warning(this, VirtualMachineWindow::tr("Export the Frames"),
                VirtualMachineWindow::tr("Cannot write %1: %2").arg(path, file.errorString()));
        }
    }

    VirtualMachineWindow* m_window;
    QCheckBox* m_follow = nullptr;
    std::map<TimelineCanvas::Category, QCheckBox*> m_kinds;
    TimelineCanvas* m_canvas = nullptr;
    QTabWidget* m_bottom = nullptr;
    QTreeWidget* m_table = nullptr;
    uint64_t m_last = 0;
    QLabel* m_busHeadline = nullptr;
    QTreeWidget* m_busFigures = nullptr;
    QTreeWidget* m_busKinds = nullptr;
    QLabel* m_busNote = nullptr;
    QDoubleSpinBox* m_from = nullptr;
    QDoubleSpinBox* m_to = nullptr;
    QTreeWidget* m_busFrames = nullptr;
    // A check box per sender on the bus; the frames of an unchecked one are left out of the list.
    QHBoxLayout* m_senderBar = nullptr;
    std::map<int, QCheckBox*> m_senderBoxes;
    std::set<int> m_hiddenSenders;
    QPushButton* m_clearWindow = nullptr;
    QPushButton* m_exportCsv = nullptr;
    QPushButton* m_exportJson = nullptr;
    double m_summedAt = 0;
    QElapsedTimer m_busClock;
};

// --- The window ---------------------------------------------------------------------------

VirtualMachineWindow::VirtualMachineWindow(
    std::function<const model::Game*()> game, ExportVariant exportVariant, QWidget* parent)
    : QWidget(parent, Qt::Window)
    , m_game(std::move(game))
    , m_export(std::move(exportVariant))
{
    setObjectName(QStringLiteral("virtualMachine"));
    setWindowTitle(tr("Virtual Machine"));
    m_session = new SimulatorSession(this);

    auto* layout = new QVBoxLayout(this);
    auto* bar = new QHBoxLayout;
    m_mode = new QComboBox;
    m_mode->setObjectName(QStringLiteral("mode"));
    m_mode->setAccessibleName(tr("Mode"));
    m_mode->addItem(tr("Bench test"), static_cast<int>(Mode::Bench));
    m_mode->addItem(tr("Lua game"), static_cast<int>(Mode::Lua));
    m_mode->addItem(tr("Original ROM"), static_cast<int>(Mode::Rom));
    m_variant = new QComboBox;
    m_variant->setObjectName(QStringLiteral("variant"));
    m_variant->setAccessibleName(tr("Variant"));
    m_benchTest = new QComboBox;
    m_benchTest->setObjectName(QStringLiteral("benchTest"));
    m_benchTest->setAccessibleName(tr("Bench test"));
    // ppuc-bus's bench, as at the cabinet (Run -> Boards): switches live, a click pulses a coil
    // or switches a lamp; the tests step through every coil or lamp by themselves.
    m_benchTest->addItem(tr("By hand"), QStringLiteral("hand"));
    m_benchTest->addItem(tr("Coil test"), QStringLiteral("coils"));
    m_benchTest->addItem(tr("Lamp test"), QStringLiteral("lamps"));
    m_startStop = new QPushButton(tr("Start"));
    m_startStop->setObjectName(QStringLiteral("startStop"));
    m_pause = new QPushButton(tr("Pause"));
    m_pause->setObjectName(QStringLiteral("pause"));
    m_pause->setCheckable(true);
    m_pause->setToolTip(tr("Holds the timeline still, so you can scroll and zoom through it, and "
                           "stops the coil or lamp test stepping. The run is still recorded "
                           "behind it, and a game keeps playing. A breakpoint on a track pauses "
                           "too. Click again to go on."));
    m_stepFrame = new QPushButton(tr("Step: Message"));
    m_stepFrame->setObjectName(QStringLiteral("stepFrame"));
    m_stepFrame->setToolTip(tr("To the next frame on the bus, whoever sent it: it is chosen, its "
                               "details show, and every view shows the machine when it ended."));
    m_stepCycle = new QPushButton(tr("Step: Cycle"));
    m_stepCycle->setObjectName(QStringLiteral("stepCycle"));
    m_stepCycle->setToolTip(tr("To the host's next output frame: one whole cycle further, the "
                               "host's frame and every board's answer."));
    m_time = new QLabel;
    m_time->setObjectName(QStringLiteral("viewTime"));
    m_time->setToolTip(tr("What the playfield and the wiring show: the machine now, or at the "
                          "time chosen on the timeline's ruler."));
    m_live = new QPushButton(tr("Back to Live"));
    m_live->setObjectName(QStringLiteral("backToLive"));
    m_live->setToolTip(tr("Shows the machine now again (Esc in the timeline)."));
    m_status = new QLabel;
    m_status->setObjectName(QStringLiteral("status"));
    // The status changes several times a second: its width must not move the bar's other
    // controls. It takes the room there is and is cut at its end.
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_status->setMinimumWidth(200);
    {
        // The time and Pause/Go On, as wide as their widest text.
        const QFontMetrics bold(QFont(m_time->font().family(), m_time->font().pointSize(), QFont::Bold));
        m_time->setMinimumWidth(bold.horizontalAdvance(tr("<b>At %1 s</b>")
                                         .arg(99999.999999, 0, 'f', 6)
                                         .remove(QStringLiteral("<b>"))
                                         .remove(QStringLiteral("</b>"))) + 16);
        m_time->setAlignment(Qt::AlignCenter);
        const QFontMetrics plain(m_pause->font());
        m_pause->setMinimumWidth(
            std::max(plain.horizontalAdvance(tr("Pause")), plain.horizontalAdvance(tr("Go On"))) + 32);
    }
    m_logFolder = new QPushButton(tr("Log Folder"));
    m_logFolder->setObjectName(QStringLiteral("logFolder"));
    m_logFolder->setToolTip(tr("Opens the folder of the last run's log: what ppuc-pinmame (or "
                               "ppuc-bus) and the board simulator wrote, and every event as JSON "
                               "lines."));
    m_logFolder->setEnabled(false);
    bar->addWidget(new QLabel(tr("Mode")));
    bar->addWidget(m_mode);
    bar->addWidget(m_variant, 1);
    bar->addWidget(m_benchTest);
    bar->addWidget(m_startStop);
    bar->addWidget(m_pause);
    bar->addWidget(m_stepFrame);
    bar->addWidget(m_stepCycle);
    bar->addWidget(m_status, 2);
    bar->addWidget(m_time);
    bar->addWidget(m_live);
    bar->addWidget(m_logFolder);
    layout->addLayout(bar);

    auto* vertical = new QSplitter(Qt::Vertical, this);
    auto* horizontal = new QSplitter(Qt::Horizontal, vertical);
    m_tabs = new QTabWidget(horizontal);
    m_tabs->setObjectName(QStringLiteral("views"));
    m_playfield = new LivePlayfield(this);
    m_wiring = new LiveWiring(this);
    m_timeline = new LiveTimeline(this);
    m_tabs->addTab(m_playfield, tr("Playfield"));
    m_tabs->addTab(m_wiring, tr("Wiring"));
    m_tabs->addTab(m_timeline, tr("Timeline"));

    auto* side = new QWidget(horizontal);
    auto* sideLayout = new QVBoxLayout(side);
    m_details = new QLabel(side);
    m_details->setObjectName(QStringLiteral("details"));
    m_details->setWordWrap(true);
    m_details->setTextFormat(Qt::RichText);
    m_details->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_hold = new QPushButton(tr("Hold"), side);
    m_hold->setCheckable(true);
    m_hold->setToolTip(tr("Keeps the switch closed until you click again."));
    m_open = new QPushButton(tr("Open in the Project"), side);
    auto* findingsTitle = new QLabel(tr("Found in this run"), side);
    QFont bold = findingsTitle->font();
    bold.setBold(true);
    findingsTitle->setFont(bold);
    m_findings = new QListWidget(side);
    m_findings->setObjectName(QStringLiteral("findings"));
    m_findings->setWordWrap(true);
    sideLayout->addWidget(m_details);
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(m_hold);
    buttons->addWidget(m_open);
    sideLayout->addLayout(buttons);
    sideLayout->addSpacing(12);
    sideLayout->addWidget(findingsTitle);
    sideLayout->addWidget(m_findings, 1);
    horizontal->addWidget(m_tabs);
    horizontal->addWidget(side);
    horizontal->setStretchFactor(0, 3);
    horizontal->setStretchFactor(1, 1);

    m_log = new QPlainTextEdit(vertical);
    m_log->setObjectName(QStringLiteral("log"));
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(3000);
    m_log->setPlaceholderText(tr("What ppuc-pinmame (or ppuc-bus) and the board simulator write."));
    vertical->addWidget(horizontal);
    vertical->addWidget(m_log);
    vertical->setStretchFactor(0, 5);
    vertical->setStretchFactor(1, 1);
    layout->addWidget(vertical, 1);

    connect(m_mode, &QComboBox::currentIndexChanged, this, [this](int) {
        fillVariants();
        updateControls();
    });
    connect(m_variant, &QComboBox::currentIndexChanged, this, [this](int) {
        useVariant();
        stateChanged();
    });
    connect(m_startStop, &QPushButton::clicked, this, [this] { running() ? stop() : start(); });
    connect(m_pause, &QPushButton::toggled, this, [this](bool paused) { setPaused(paused); });
    connect(m_stepFrame, &QPushButton::clicked, this, [this] { step(false); });
    connect(m_stepCycle, &QPushButton::clicked, this, [this] { step(true); });
    connect(m_live, &QPushButton::clicked, this, [this] { setTimeCursor(std::nullopt); });
    connect(m_logFolder, &QPushButton::clicked, this, [this] {
        if (!m_session->logFolder().isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(m_session->logFolder()));
        }
    });
    connect(m_hold, &QPushButton::clicked, this, [this] { press(m_selected, true); });
    connect(m_open, &QPushButton::clicked, this, [this] {
        if (!m_selected.empty()) {
            Q_EMIT openRequested(m_selected);
        }
    });
    connect(m_findings, &QListWidget::itemClicked, this,
        [this](QListWidgetItem* item) { select(toUtf8(item->data(Qt::UserRole).toString())); });
    connect(m_findings, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (item && m_findings->hasFocus()) {
            select(toUtf8(item->data(Qt::UserRole).toString()));
        }
    });
    connect(m_session, &SimulatorSession::stateChanged, this, &VirtualMachineWindow::stateChanged);
    connect(m_session, &SimulatorSession::output, this,
        [this](const QString& line) { m_log->appendPlainText(line); });
    connect(m_session, &SimulatorSession::finished, this, [this](const QString& why) {
        m_log->appendPlainText(why);
        stop();
    });

    m_bus = new BusSession(this);
    m_busWait = new QTimer(this);
    m_busWait->setInterval(100);
    m_benchTimer = new QTimer(this);
    connect(m_busWait, &QTimer::timeout, this, [this] {
        if (!m_session->listening()) {
            return;
        }
        m_busWait->stop();
        QString error;
        if (!m_bus->start(findBusTool(loadRunSettings()), m_session->busPort(), &error)) {
            m_log->appendPlainText(error);
            stop();
        }
    });
    connect(m_bus, &BusSession::ready, this,
        [this] { m_bus->send("bench", { bus::arg("gameFolder", m_benchFolder.toStdString()) }); });
    connect(m_bus, &BusSession::log, this, &VirtualMachineWindow::hostSaid);
    connect(m_bus, &BusSession::busEvent, this, [this](const bus::Event& event) {
        if (event.ev == "bench") {
            m_bench = bus::bench(event);
            m_benchReady = true;
            m_log->appendPlainText(tr("The bench runs: %1 switches, %2 coils, %3 lamps.")
                    .arg(m_bench.switches.size())
                    .arg(m_bench.coils.size())
                    .arg(m_bench.lamps.size()));
            const QString test = m_benchTest->currentData().toString();
            if (test == QLatin1String("coils")) {
                m_benchTimer->start(1000);
            } else if (test == QLatin1String("lamps")) {
                m_benchTimer->start(500);
            }
            updateDetails();
        } else if (event.ev == "error") {
            m_log->appendPlainText(
                QStringLiteral("ppuc-bus: ") + QString::fromStdString(event.text("message")));
        }
    });
    connect(m_bus, &BusSession::finished, this, [this](const QString& why) {
        if (!why.isEmpty()) {
            m_log->appendPlainText(why);
        }
        m_benchReady = false;
        m_benchTimer->stop();
    });
    connect(m_benchTimer, &QTimer::timeout, this, &VirtualMachineWindow::benchStep);

    updateTime();
    m_timeline->showBusWindow();
    refresh();
    resize(1400, 900);
}

VirtualMachineWindow::~VirtualMachineWindow()
{
    m_bus->disconnect(this);
    m_session->disconnect(this);
    m_bus->stop();
    m_session->stop();
}

VirtualMachineWindow::TimelineView VirtualMachineWindow::timelineView() const
{
    const TimelineCanvas* canvas = m_timeline->canvas();
    TimelineView view;
    view.begin = canvas->viewBegin();
    view.secondsPerPixel = canvas->secondsPerPixel();
    view.following = canvas->following();
    view.namesWidth = TimelineCanvas::kNames;
    int y = TimelineCanvas::kRuler + TimelineCanvas::kRowHeight / 2 - canvas->scrollTop();
    for (const TimelineCanvas::Row& row : canvas->rows()) {
        view.tracks.push_back(
            { row.label, row.componentId, row.type == TimelineCanvas::Row::Type::Header, y });
        y += TimelineCanvas::kRowHeight;
    }
    return view;
}

QWidget* VirtualMachineWindow::timelineCanvas() const { return m_timeline->canvas(); }

bool VirtualMachineWindow::wiringShows(const std::string& componentId) const
{
    for (const runtime::DiagramSheet& sheet : m_wiring->canvas()->sheets()) {
        for (const runtime::DiagramItem& item : sheet.items) {
            if (item.componentId == componentId) {
                return true;
            }
        }
    }
    return false;
}

QColor VirtualMachineWindow::wiringLight(const std::string& componentId) const
{
    return m_wiring->canvas()->light(componentId);
}

double VirtualMachineWindow::wiringFlash(const std::string& componentId) const
{
    return m_wiring->canvas()->flash(componentId);
}

QString VirtualMachineWindow::logsFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("logs/virtual-machine"));
}

const sim::MachineState& VirtualMachineWindow::state() const { return m_session->state(); }

bool VirtualMachineWindow::running() const { return m_session->running(); }

void VirtualMachineWindow::fillVariants()
{
    const model::Game* game = m_game();
    const QString previous = m_variant->currentData().toString();
    const QSignalBlocker block(m_variant);
    m_variant->clear();
    if (game) {
        const Mode mode = static_cast<Mode>(m_mode->currentData().toInt());
        for (const Component* variant : runtime::variants(*game)) {
            const bool lua = runtime::variantEngine(*variant) == "script";
            if ((mode == Mode::Lua && !lua) || (mode == Mode::Rom && lua)) {
                continue;
            }
            m_variant->addItem(ComponentEditor::componentLabel(*variant), fromUtf8(variant->id));
        }
    }
    m_variant->setCurrentIndex(std::max(0, m_variant->findData(previous)));
    useVariant();
}

std::string VirtualMachineWindow::variant() const
{
    return toUtf8(m_variant->currentData().toString());
}

void VirtualMachineWindow::setVariant(const std::string& variantId)
{
    const int index = m_variant->findData(fromUtf8(variantId));
    if (index >= 0 && !running()) {
        m_variant->setCurrentIndex(index);
    }
}

void VirtualMachineWindow::useVariant()
{
    // What the export of the variant runs: its own playfield over the machine's, its numbers,
    // its settings. The devices keep their ids, so a selection stays.
    const model::Game* project = m_game();
    m_resolved = project
        ? std::make_unique<model::Game>(runtime::resolveVariant(*project, variant()))
        : nullptr;
    m_map = m_resolved ? std::make_unique<sim::LiveMap>(*m_resolved) : nullptr;
    m_timeline->setProject(project ? project->projectId() : std::string());
    if (!m_selected.empty() && !(m_resolved && m_resolved->find(m_selected))) {
        m_selected.clear();
        m_selectedEvent = 0;
    }
    m_wiring->rebuild(variant());
    m_playfield->rebuild();
    m_timeline->update();
}

void VirtualMachineWindow::refresh()
{
    fillVariants();
    stateChanged();
    updateControls();
}

void VirtualMachineWindow::updateControls()
{
    const bool on = running();
    const Mode mode = static_cast<Mode>(m_mode->currentData().toInt());
    m_mode->setEnabled(!on);
    m_variant->setEnabled(!on);
    m_benchTest->setVisible(mode == Mode::Bench);
    m_benchTest->setEnabled(!on);
    m_startStop->setText(on ? tr("Stop") : tr("Start"));
    // Always there, so it does not come and go; it works while the machine runs.
    m_pause->setEnabled(on);
    updateStepper();
    m_startStop->setEnabled(on || m_variant->count() > 0);
    if (!on) {
        m_status->setText(m_variant->count() == 0
                ? (mode == Mode::Lua ? tr("The project has no Lua game.")
                                     : tr("The project has no ROM variant."))
                : tr("Stopped."));
    }
}

void VirtualMachineWindow::start()
{
    const model::Game* game = this->game();
    if (!game || m_variant->count() == 0) {
        return;
    }
    const RunSettings settings = loadRunSettings();
    const bool bench = static_cast<Mode>(m_mode->currentData().toInt()) == Mode::Bench;
    const QString simulator = findBoardSimulator(settings);
    const QString ppuc = findPpucPinmame(settings);
    const QString busTool = findBusTool(settings);
    if (simulator.isEmpty()) {
        QMessageBox::warning(this, tr("Virtual Machine"),
            tr("The board simulator, ppuc-io-sim, was not found beside ppuc-pinmame "
               "or on the PATH. It comes with ppuc in its sim/ folder, and with the tool's "
               "package where that brings ppuc; a ppuc for Windows has it since December "
               "2026. ppuc's build.sh builds it into ppuc/sim/, io-boards' sim/build.sh on "
               "its own."));
        return;
    }
    if (bench && busTool.isEmpty()) {
        QMessageBox::warning(this, tr("Virtual Machine"),
            tr("ppuc-bus was not found. It comes with ppuc, beside ppuc-pinmame: choose that "
               "ppuc-pinmame in Settings under Run."));
        return;
    }
    if (!bench && ppuc.isEmpty()) {
        QMessageBox::warning(this, tr("Virtual Machine"),
            tr("ppuc-pinmame was not found: choose it in Settings, under Run."));
        return;
    }
    QString error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const std::optional<QString> folder
        = m_export(toUtf8(m_variant->currentData().toString()), &error);
    QApplication::restoreOverrideCursor();
    if (!folder) {
        QMessageBox::critical(this, tr("Virtual Machine"), error);
        return;
    }
    m_issues.clear();
    m_held.clear();
    m_selectedEvent = 0;
    m_frame.reset();
    m_span.reset();
    m_at.reset();
    m_hostFailure.clear();
    m_stoppedConfiguring = false;
    setPaused(false);
    m_breakArmedAt = 0;
    const value::Value* door = model::fieldAt(game->game().fields, "ioBoards.coinDoorClosedSwitch");
    m_doorSwitch = door ? static_cast<int>(door->toInteger().value_or(0)) : 0;
    m_doorClosed = false;
    m_findings->clear();
    m_timeline->clear();
    updateTime();
    m_log->clear();
    m_host = bench ? QStringLiteral("ppuc-bus") : QStringLiteral("ppuc-pinmame");
    m_log->appendPlainText(tr("ppuc-io-sim: %1").arg(simulator));
    if (bench) {
        m_log->appendPlainText(tr("ppuc-bus: %1").arg(busTool));
    } else {
        m_log->appendPlainText(tr("ppuc-pinmame: %1").arg(ppuc));
    }
    // A folder per run, named by when it started and what ran; the oldest go.
    QDir logs(logsFolder());
    const QString run = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))
        + QStringLiteral("-") + QFileInfo(*folder).fileName();
    logs.mkpath(run);
    const QStringList runs = logs.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (qsizetype i = 0; i + kRunLogsKept < runs.size(); ++i) {
        QDir(logs.filePath(runs[i])).removeRecursively();
    }
    m_session->setLogFolder(logs.filePath(run));
    m_logFolder->setEnabled(true);
    m_log->appendPlainText(tr("Log: %1").arg(QDir::toNativeSeparators(logs.filePath(run))));
    if (bench) {
        // The boards alone; ppuc-bus comes to the bus once the simulator listens.
        if (!m_session->start(simulator, *folder, QString(), {}, &error)) {
            QMessageBox::critical(this, tr("Virtual Machine"), error);
            return;
        }
        startBench(*folder);
    } else if (!m_session->start(simulator, *folder, appExecutable(ppuc),
                   ppucArguments(*folder, Connection::Boards, QString()), &error)) {
        QMessageBox::critical(this, tr("Virtual Machine"), error);
        return;
    }
    Q_EMIT issuesChanged();
    updateControls();
}

void VirtualMachineWindow::startBench(const QString& gameFolder)
{
    m_benchFolder = gameFolder;
    m_benchReady = false;
    m_bench = {};
    m_benchIndex = 0;
    m_benchLamp = -1;
    m_lampsOn.clear();
    m_busWait->start();
}

void VirtualMachineWindow::benchStep()
{
    if (!m_benchReady || m_paused) {
        return;
    }
    const QString test = m_benchTest->currentData().toString();
    if (test == QLatin1String("coils") && !m_bench.coils.empty()) {
        // Every coil in turn, once a second; ppuc-bus refuses the game-on relay, which stays on.
        const bus::BenchDevice& coil = m_bench.coils[m_benchIndex++ % m_bench.coils.size()];
        m_bus->send("coil", { bus::arg("number", coil.number) });
    } else if (test == QLatin1String("lamps") && !m_bench.lamps.empty()) {
        if (m_benchLamp >= 0) {
            m_bus->send("lamp", { bus::arg("number", m_benchLamp), bus::flagArg("on", false) });
        }
        // ppuc-bus lists every LED, and a lamp with several LEDs shares one number:
        // step through the numbers, each once, so every lamp is lit for one step.
        std::vector<int> numbers;
        for (const bus::BenchDevice& lamp : m_bench.lamps) {
            if (std::find(numbers.begin(), numbers.end(), lamp.number) == numbers.end()) {
                numbers.push_back(lamp.number);
            }
        }
        m_benchLamp = numbers[m_benchIndex++ % numbers.size()];
        m_bus->send("lamp", { bus::arg("number", m_benchLamp), bus::flagArg("on", true) });
    }
}

void VirtualMachineWindow::stop()
{
    if (m_bus->running() && !m_benchReady) {
        m_stoppedConfiguring = true;
        m_log->appendPlainText(
            tr("Stopped while ppuc-bus was still configuring the boards (%1 settings "
               "acknowledged so far). What it says next about boards that did not acknowledge "
               "comes from this stop.")
                .arg(configAcks()));
    }
    m_busWait->stop();
    m_benchTimer->stop();
    // ppuc-bus first: it switches every output off before the boards go.
    m_bus->stop();
    m_benchReady = false;
    m_session->stop();
    m_held.clear();
    updateControls();
}

void VirtualMachineWindow::closeEvent(QCloseEvent* event)
{
    stop();
    QWidget::closeEvent(event);
}

void VirtualMachineWindow::setPaused(bool paused)
{
    if (paused == m_paused) {
        return;
    }
    m_paused = paused;
    {
        const QSignalBlocker block(m_pause);
        m_pause->setChecked(paused);
    }
    m_pause->setText(paused ? tr("Go On") : tr("Pause"));
    m_timeline->canvas()->hold(paused ? std::optional<double>(state().now()) : std::nullopt);
    if (!paused) {
        m_breakArmedAt = state().now();
    }
    updateStepper();
    if (running()) {
        m_log->appendPlainText(paused ? tr("Paused; the run goes on behind the held timeline.")
                                      : tr("Goes on."));
    }
}

void VirtualMachineWindow::checkBreakpoints()
{
    TimelineCanvas* canvas = m_timeline->canvas();
    if (!running() || m_paused || canvas->breakpoints().empty()) {
        return;
    }
    const sim::MachineState& state = m_session->state();
    // The earliest change after the armed time of any track with a breakpoint. A track's first
    // value counts only when it is not 0: a lamp seen off at the start has not changed.
    std::optional<double> hit;
    sim::ChannelKey which;
    for (const sim::ChannelKey& key : canvas->breakpoints()) {
        const sim::Channel* channel = state.channel(key);
        if (!channel || channel->samples.empty()) {
            continue;
        }
        const auto& samples = channel->samples;
        auto it = std::upper_bound(samples.begin(), samples.end(), m_breakArmedAt,
            [](double at, const sim::Sample& sample) { return at < sample.t; });
        for (; it != samples.end(); ++it) {
            const bool changed
                = it == samples.begin() ? it->value != 0 : it->value != std::prev(it)->value;
            if (changed) {
                if (!hit || it->t < *hit) {
                    hit = it->t;
                    which = key;
                }
                break;
            }
        }
    }
    m_breakArmedAt = state.now();
    if (!hit) {
        return;
    }
    QString name = canvas->labelOf(which);
    if (name.isEmpty()) {
        name = tr("a track");
    }
    m_log->appendPlainText(tr("Breakpoint: %1 changed at %2 s.").arg(name).arg(*hit, 0, 'f', 6));
    setPaused(true);
    setTimeCursor(*hit);
}

void VirtualMachineWindow::updateStepper()
{
    const bool can = (!running() || m_paused) && !state().frames().empty();
    m_stepFrame->setEnabled(can);
    m_stepCycle->setEnabled(can);
}

void VirtualMachineWindow::step(bool cycle)
{
    const std::deque<sim::Frame>& frames = state().frames();
    if (frames.empty()) {
        return;
    }
    // From the chosen frame, else the time shown, else where the timeline holds or the run is.
    TimelineCanvas* canvas = m_timeline->canvas();
    const double from = m_frame ? m_frame->first
        : m_at                  ? *m_at
        : canvas->heldAt()      ? *canvas->heldAt()
                                : state().now();
    auto it = std::upper_bound(frames.begin(), frames.end(), from + 1e-9,
        [](double at, const sim::Frame& f) { return at < f.start; });
    while (cycle && it != frames.end() && !(it->board < 0 && it->type == "output")) {
        ++it;
    }
    if (it == frames.end()) {
        m_log->appendPlainText(cycle ? tr("No later cycle recorded yet.")
                                     : tr("No later frame recorded yet."));
        return;
    }
    const double end = it->start + it->duration;
    // Past where the timeline holds: it holds there now.
    if (canvas->heldAt() && end > *canvas->heldAt()) {
        canvas->hold(end);
    }
    selectFrame(it->start, it->board);
    setTimeCursor(end);
    canvas->showTime(it->start);
}

void VirtualMachineWindow::setTimeCursor(std::optional<double> t)
{
    m_at = t;
    updateTime();
    m_playfield->update();
    m_wiring->refresh();
    m_timeline->update();
    updateDetails();
}

void VirtualMachineWindow::updateTime()
{
    if (m_at) {
        m_time->setText(tr("<b>At %1 s</b>").arg(*m_at, 0, 'f', 6));
        m_time->setStyleSheet(QStringLiteral("QLabel { background: %1; color: %2; padding: 2px "
                                             "6px; border-radius: 3px; }")
                                  .arg(palette().color(QPalette::Highlight).name(),
                                      palette().color(QPalette::HighlightedText).name()));
    } else {
        m_time->setText(tr("Live"));
        m_time->setStyleSheet(QString());
    }
    m_live->setEnabled(m_at.has_value());
}

bool VirtualMachineWindow::active(const std::string& componentId) const
{
    if (!m_map) {
        return false;
    }
    return m_at ? m_map->isActiveAt(state(), componentId, *m_at)
                : m_map->isActive(state(), componentId);
}

std::string VirtualMachineWindow::ledColour(const std::string& componentId) const
{
    if (!m_map) {
        return { };
    }
    return m_at ? m_map->ledColorAt(state(), componentId, *m_at)
                : m_map->ledColor(state(), componentId);
}

void VirtualMachineWindow::setTimeWindow(std::optional<std::pair<double, double>> window)
{
    if (window && window->first > window->second) {
        std::swap(window->first, window->second);
    }
    m_span = window;
    m_timeline->canvas()->update();
    m_timeline->showBusWindow();
}

sim::BusSummary VirtualMachineWindow::busSummary() const
{
    return m_span ? sim::summarizeBus(state().frames(), m_span->first, m_span->second,
                        state().framesDropped())
                  : sim::BusSummary();
}

void VirtualMachineWindow::selectFrame(double start, int board)
{
    m_frame = std::make_pair(start, board);
    m_selected.clear();
    m_selectedEvent = 0;
    m_playfield->update();
    m_wiring->update();
    m_timeline->canvas()->update();
    updateDetails();
}

std::optional<std::size_t> VirtualMachineWindow::selectedFrameIndex() const
{
    if (!m_frame) {
        return std::nullopt;
    }
    const std::deque<sim::Frame>& frames = state().frames();
    const auto [first, last] = sim::framesBetween(frames, m_frame->first, m_frame->first);
    for (std::size_t i = first; i < last; ++i) {
        if (frames[i].board == m_frame->second) {
            return i;
        }
    }
    return std::nullopt;
}

void VirtualMachineWindow::hostSaid(const QString& line)
{
    m_log->appendPlainText(QStringLiteral("ppuc-bus: ") + line);
    m_session->logHost(line);
    // libppuc's startup ended without the boards configured: a finding, unless Stop came while it
    // was still at it.
    const bool failed = line.contains(QLatin1String("startup aborted"))
        || line.contains(QLatin1String("boards without config ACK"))
        || line.contains(QLatin1String("did not acknowledge configuration"))
        || line.contains(QLatin1String("aborting startup attempt"));
    if (failed && !m_stoppedConfiguring) {
        m_hostFailure.push_back(line.trimmed().toStdString());
        stateChanged();
    }
}

int VirtualMachineWindow::configAcks() const
{
    int acks = 0;
    for (const sim::Frame& f : state().frames()) {
        acks += f.board >= 0 && f.type == "configAck" && f.crc ? 1 : 0;
    }
    return acks;
}

sim::FrameText VirtualMachineWindow::frameText(std::size_t index) const
{
    return sim::describeFrame(state(), index, game());
}

const sim::Frame* VirtualMachineWindow::selectedFrame() const
{
    if (!m_frame) {
        return nullptr;
    }
    const std::deque<sim::Frame>& frames = state().frames();
    const auto [first, last] = sim::framesBetween(frames, m_frame->first, m_frame->first);
    for (std::size_t i = first; i < last; ++i) {
        if (frames[i].board == m_frame->second) {
            return &frames[i];
        }
    }
    return nullptr;
}

void VirtualMachineWindow::select(const std::string& componentId, uint64_t seq)
{
    m_frame.reset();
    m_selected = componentId;
    m_selectedEvent = seq;
    m_playfield->update();
    m_wiring->update();
    m_timeline->reveal(componentId, seq);
    updateDetails();
}

void VirtualMachineWindow::press(const std::string& componentId, bool hold)
{
    // The bench drives outputs itself: a coil is pulsed, a lamp switched.
    const model::Component* component = game() ? game()->find(componentId) : nullptr;
    if (m_benchReady && component) {
        const int output = static_cast<int>(model::intField(component->fields, "number", -1));
        const bool lamp = component->kind == model::ComponentKind::MatrixLamp
            || component->kind == model::ComponentKind::Led
            || (component->kind == model::ComponentKind::Output
                && model::textField(component->fields, "type") == "lamp");
        if (component->kind == model::ComponentKind::Led && model::mixesLamps(component->fields)) {
            // All three lamps together: white, then dark again.
            const std::vector<int64_t> mixed = model::lampsOf(*component);
            const bool now = std::none_of(mixed.begin(), mixed.end(), [this](int64_t number) {
                return std::find(m_lampsOn.begin(), m_lampsOn.end(), number) != m_lampsOn.end();
            });
            for (const int64_t number : mixed) {
                const int n = static_cast<int>(number);
                m_lampsOn.erase(std::remove(m_lampsOn.begin(), m_lampsOn.end(), n),
                                m_lampsOn.end());
                if (now) {
                    m_lampsOn.push_back(n);
                }
                m_bus->send("lamp", { bus::arg("number", n), bus::flagArg("on", now) });
            }
            return;
        }
        if (lamp && output >= 0) {
            const auto on = std::find(m_lampsOn.begin(), m_lampsOn.end(), output);
            const bool now = on == m_lampsOn.end();
            if (now) {
                m_lampsOn.push_back(output);
            } else {
                m_lampsOn.erase(on);
            }
            m_bus->send("lamp", { bus::arg("number", output), bus::flagArg("on", now) });
            return;
        }
        if (component->kind == model::ComponentKind::Output && output >= 0) {
            m_bus->send("coil", { bus::arg("number", output) });
            return;
        }
    }
    const int number = m_map ? m_map->switchNumber(componentId) : -1;
    if (number < 0 || !running()) {
        return;
    }
    const auto held = std::find(m_held.begin(), m_held.end(), number);
    if (held != m_held.end()) {
        // A held switch: released by the next click.
        m_held.erase(held);
        m_session->setSwitch(number, false);
    } else if (hold) {
        m_held.push_back(number);
        m_session->setSwitch(number, true);
    } else {
        // About what a ball takes to roll over a switch, longer than any debounce.
        m_session->pulseSwitch(number, 120);
    }
    updateDetails();
}

void VirtualMachineWindow::stateChanged()
{
    const sim::MachineState& state = m_session->state();
    if (running() && m_doorSwitch > 0 && !m_doorClosed) {
        for (const auto& [address, board] : state.boards()) {
            if (std::find(board.switches.begin(), board.switches.end(), m_doorSwitch)
                != board.switches.end()) {
                m_doorClosed = true;
                m_held.push_back(m_doorSwitch);
                m_session->setSwitch(m_doorSwitch, true);
                m_log->appendPlainText(
                    tr("Coin door closed (switch %1); open it with Hold.").arg(m_doorSwitch));
            }
        }
    }
    checkBreakpoints();
    m_playfield->update();
    m_wiring->refresh();
    m_timeline->update();
    if (running()) {
        const sim::Bus& bus = state.bus();
        int boards = 0;
        for (const auto& [address, board] : state.boards()) {
            boards += board.state == "running" ? 1 : 0;
        }
        QString host = bus.host ? tr("%1 on the bus").arg(m_host) : tr("waiting for %1").arg(m_host);
        if (m_paused && m_benchReady) {
            host += m_benchLamp >= 0 ? tr("; lamp test paused at lamp %1").arg(m_benchLamp)
                                     : tr("; bench test paused");
        } else if (m_paused) {
            host += tr("; timeline paused");
        }
        if (bus.host && m_bus->running() && !m_benchReady && m_hostFailure.empty()) {
            host = tr("%1 configures the boards: %2 settings acknowledged")
                       .arg(m_host)
                       .arg(configAcks());
        }
        m_status->setText(tr("Running: %1 boards, %2 frames/s, bus %3 %; %4")
                .arg(boards)
                .arg(bus.framesPerSecond, 0, 'f', 0)
                .arg(bus.wireLoad * 100, 0, 'f', 0)
                .arg(host));
    }
    if (m_map) {
        std::vector<validate::Issue> issues = sim::runIssues(state, *m_map);
        if (!m_hostFailure.empty()) {
            std::string said;
            for (const std::string& line : m_hostFailure) {
                said += (said.empty() ? "" : " ") + line;
            }
            text::Message message = text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                    "Virtual machine: %1 could not configure the boards, the bench does not run. "
                    "It said: %2 The bus lanes of the timeline show which board answered what."),
                text::literal(m_host.toStdString()), text::literal(said));
            issues.push_back({ validate::Severity::Error, std::string(), std::string(),
                text::render(message), 0, std::move(message) });
        }
        const bool changed = issues.size() != m_issues.size()
            || !std::equal(issues.begin(), issues.end(), m_issues.begin(),
                [](const validate::Issue& a, const validate::Issue& b) {
                    return a.message == b.message;
                });
        if (changed) {
            m_issues = std::move(issues);
            m_findings->clear();
            for (const validate::Issue& issue : m_issues) {
                auto* item = new QListWidgetItem(translated(issue.text, issue.message), m_findings);
                item->setData(Qt::UserRole, fromUtf8(issue.componentId));
            }
            Q_EMIT issuesChanged();
        }
    }
    updateDetails();
}

void VirtualMachineWindow::updateDetails()
{
    const model::Game* game = this->game();
    const Component* component = game && !m_selected.empty() ? game->find(m_selected) : nullptr;
    const int number = m_map ? m_map->switchNumber(m_selected) : -1;
    m_hold->setEnabled(number >= 0 && running());
    m_hold->setChecked(
        number >= 0 && std::find(m_held.begin(), m_held.end(), number) != m_held.end());
    m_open->setEnabled(component != nullptr);
    if (const sim::Frame* f = component ? nullptr : selectedFrame()) {
        // A heading, what it says, its fields as a table, its bytes last.
        QString text = tr("<h3>Frame: %1</h3>").arg(fromUtf8(f->type).toHtmlEscaped());
        QString rows;
        auto row = [&rows](const QString& key, const QString& value, bool bad = false) {
            rows += QStringLiteral("<tr><td valign='top' style='padding-right:10px'>%1</td><td%3>%2"
                                   "</td></tr>")
                        .arg(key.toHtmlEscaped(), value.toHtmlEscaped(),
                            bad ? QStringLiteral(" style='color:%1'").arg(kFinding.name())
                                : QString());
        };
        if (const std::optional<std::size_t> index = selectedFrameIndex()) {
            const sim::FrameText said = frameText(*index);
            if (said.lines.size() > 1) {
                text += QStringLiteral("<p><b>%1</b></p>")
                            .arg(fromUtf8(said.lines[1]).toHtmlEscaped());
            }
            for (std::size_t i = 2; i < said.lines.size(); ++i) {
                const QString line = fromUtf8(said.lines[i]);
                if (line.startsWith(QLatin1String("Switch token"))) {
                    continue;
                }
                const qsizetype colon = line.indexOf(QLatin1String(": "));
                if (colon > 0) {
                    row(line.left(colon), line.mid(colon + 2));
                } else {
                    row(QString(), line);
                }
            }
        }
        row(tr("Sender"), frameSender(f->board, m_host));
        row(tr("Start"), tr("%1 s").arg(f->start, 0, 'f', 6));
        row(tr("On the wire"),
            tr("%1 µs, %2 bytes").arg(f->duration * 1e6, 0, 'f', 0).arg(f->length));
        row(tr("CRC"),
            f->collision ? tr("collision: two senders at once, nobody could read it")
                : f->crc ? tr("right")
                         : tr("wrong: damaged, or these bytes are no frame"),
            f->bad());
        if (f->sequence >= 0) {
            row(tr("Switch token to"), f->next < 0 ? tr("nobody") : tr("board %1").arg(f->next));
            row(tr("Sequence · epoch · flags"),
                QStringLiteral("%1 · %2 · %3").arg(f->sequence).arg(f->epoch).arg(f->flags));
        }
        text += QStringLiteral("<table cellspacing='0' cellpadding='2'>%1</table>").arg(rows);
        text += tr("<p><b>Bytes</b><br><tt>%1</tt></p>").arg(groupedHex(f->hex));
        m_details->setText(text);
        return;
    }
    if (!component) {
        m_details->setText(tr("<p>Click a switch to press it: on the playfield, in the wiring "
                              "(Alt-click), or choose it in the timeline. Shift-click or the "
                              "context menu holds it.</p><p>Every view shows the same run: what "
                              "you choose in one is chosen in the others.</p>")
            + (m_benchReady ? tr("<p>The bench runs on ppuc-bus: click a coil to pulse it (for "
                                 "its maximum pulse time, at most 100 ms), a lamp to switch it "
                                 "on or off.</p>")
                            : QString()));
        return;
    }
    const sim::MachineState& state = m_session->state();
    QString text = QStringLiteral("<p><b>%1</b></p>")
                       .arg(ComponentEditor::componentLabel(*component).toHtmlEscaped());
    const auto [board, pin] = m_map ? m_map->boardPin(m_selected) : std::make_pair(-1, -1);
    if (board >= 0) {
        text += tr("<p>Board %1, GPIO %2</p>").arg(board).arg(pin);
    }
    if (m_at) {
        const bool on = active(m_selected);
        text += QStringLiteral("<p>%1</p>")
                    .arg((number >= 0 ? (on ? tr("Closed at %1 s.") : tr("Open at %1 s."))
                                      : (on ? tr("On at %1 s.") : tr("Off at %1 s.")))
                            .arg(*m_at, 0, 'f', 6));
    } else if (running()) {
        const bool on = active(m_selected);
        text += QStringLiteral("<p>%1</p>")
                    .arg(number >= 0 ? (on ? tr("Closed now.") : tr("Open now."))
                                     : (on ? tr("On now.") : tr("Off now.")));
    }
    if (const Event* chosen = m_selectedEvent ? state.event(m_selectedEvent) : nullptr) {
        text += tr("<p>Event %1 at %2 s: %3</p>")
                    .arg(chosen->seq)
                    .arg(chosen->t, 0, 'f', 4)
                    .arg(describe(*chosen, m_host).toHtmlEscaped());
        if (chosen->cause) {
            text += tr("<p>Caused by: %1</p>").arg(causeText(*chosen).toHtmlEscaped());
        }
        const std::vector<const Event*> effects = state.effectsOf(chosen->seq);
        if (!effects.empty()) {
            text += tr("<p>What followed:</p><ul>");
            for (const Event* e : effects) {
                text += QStringLiteral("<li>+%1 ms: %2</li>")
                            .arg((e->t - chosen->t) * 1000, 0, 'f', 1)
                            .arg(describe(*e, m_host).toHtmlEscaped());
            }
            text += QStringLiteral("</ul>");
        }
    }
    m_details->setText(text);
}

} // namespace ppucconfig::app
