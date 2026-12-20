#include "VirtualMachineWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QTabWidget>
#include <QToolTip>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <set>

#include "ComponentEditor.h"
#include "PlayfieldPage.h"
#include "Run.h"
#include "SimulatorSession.h"
#include "Translations.h"
#include "WiringDiagramWindow.h"
#include "model/Schema.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "runtime/WiringDiagram.h"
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
QString describe(const Event& e)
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
        return T::tr("Finding: %1").arg(fromUtf8(e.what));
    case Event::Kind::Host:
        return e.on ? T::tr("ppuc-pinmame on the bus") : T::tr("ppuc-pinmame left the bus");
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
                QString::number(model::intField(component.fields, "number")), component.kind });
        }
        update();
    }

    void update()
    {
        const sim::LiveMap* map = m_window->map();
        const sim::MachineState& state = m_window->state();
        std::vector<PlayfieldCanvas::Dot> dots;
        dots.reserve(m_base.size());
        for (const Base& base : m_base) {
            PlayfieldCanvas::Dot dot;
            dot.id = base.id;
            dot.label = base.label;
            dot.x = base.x;
            dot.y = base.y;
            dot.marker = base.marker;
            const bool active = map && map->isActive(state, base.id);
            if (isSwitch(base.kind)) {
                dot.color = active ? kSwitchOn : QColor();
            } else if (base.kind == ComponentKind::Led) {
                const std::string colour = map ? map->ledColor(state, base.id) : std::string();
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
    }

    void setSheets(std::vector<runtime::DiagramSheet> sheets)
    {
        m_sheets = std::move(sheets);
        resizeToSheets();
    }

    void zoom(double factor)
    {
        m_scale = std::clamp(m_scale * factor, 1.0, 10.0);
        resizeToSheets();
    }

    [[nodiscard]] const std::vector<runtime::DiagramSheet>& sheets() const { return m_sheets; }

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
        const sim::LiveMap* map = m_window->map();
        const sim::MachineState& state = m_window->state();
        const model::Game* game = m_window->game();
        for (const runtime::DiagramSheet& sheet : m_sheets) {
            paintDiagramSheet(painter, sheet);
            // What is live, over the drawing: closed, on, lit; the selection in red.
            for (const runtime::DiagramItem& item : sheet.items) {
                if (item.componentId.empty()) {
                    continue;
                }
                const bool selected = item.componentId == m_window->selected();
                const bool active = map && map->isActive(state, item.componentId);
                if (!active && !selected) {
                    continue;
                }
                QColor colour = kOutputOn;
                if (const Component* component = game ? game->find(item.componentId) : nullptr) {
                    if (isSwitch(component->kind)) {
                        colour = kSwitchOn;
                    } else if (component->kind == ComponentKind::Led) {
                        colour = kLampOn;
                    }
                }
                const QRectF area = diagramItemArea(item);
                if (active) {
                    QColor fill = colour;
                    fill.setAlpha(item.kind == runtime::DiagramItem::Kind::Wire ? 200 : 90);
                    if (item.kind == runtime::DiagramItem::Kind::Wire
                        || item.kind == runtime::DiagramItem::Kind::Line) {
                        painter.setPen(
                            QPen(fill, std::max(1.2, item.width * 4), Qt::SolidLine, Qt::RoundCap));
                        painter.drawLine(QPointF(item.x1, item.y1), QPointF(item.x2, item.y2));
                    } else {
                        painter.fillRect(area, fill);
                    }
                }
                if (selected && item.kind == runtime::DiagramItem::Kind::Rect) {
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

    static constexpr double kGap = 10;
    VirtualMachineWindow* m_window;
    std::vector<runtime::DiagramSheet> m_sheets;
    double m_scale = 3;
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
    [[nodiscard]] LiveWiringCanvas* canvas() const { return m_canvas; }

private:
    VirtualMachineWindow* m_window;
    QScrollArea* m_scroll = nullptr;
    LiveWiringCanvas* m_canvas = nullptr;
};

// --- The timeline -------------------------------------------------------------------------

class TimelineCanvas : public QWidget {
public:
    explicit TimelineCanvas(VirtualMachineWindow* window, QWidget* parent)
        : QWidget(parent)
        , m_window(window)
    {
        setObjectName(QStringLiteral("timelineCanvas"));
        setMinimumHeight(180);
        setMouseTracking(true);
    }

    void setSpan(double seconds)
    {
        m_span = seconds;
        update();
    }
    void setFrozenAt(std::optional<double> t)
    {
        m_frozen = t;
        update();
    }

    // The lanes: switches from the simulator, then the boards by their place on the bus.
    [[nodiscard]] std::vector<int> lanes() const
    {
        std::vector<int> lanes = { -1 };
        for (const auto& [address, board] : m_window->state().boards()) {
            lanes.push_back(address);
        }
        return lanes;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), palette().base());
        const sim::MachineState& state = m_window->state();
        const std::vector<int> lanesShown = lanes();
        const double laneHeight
            = std::max(24.0, (height() - 28.0) / static_cast<double>(lanesShown.size()));
        const double left = 110;
        const double width = std::max(10.0, this->width() - left - 12);
        // The window of time: ending now, or around the event chosen.
        double end = m_frozen.value_or(state.now());
        const Event* chosen
            = m_window->selectedEvent() ? state.event(m_window->selectedEvent()) : nullptr;
        if (chosen) {
            end = chosen->t + m_span * 0.8;
        }
        const double begin = end - m_span;
        auto x = [&](double t) { return left + (t - begin) / m_span * width; };
        auto laneOf = [&](const Event& e) {
            const int key = e.kind == Event::Kind::Switch || e.board < 0 ? -1 : e.board;
            const auto it = std::find(lanesShown.begin(), lanesShown.end(), key);
            return it == lanesShown.end() ? 0 : static_cast<int>(it - lanesShown.begin());
        };
        auto y = [&](const Event& e) { return 24 + laneHeight * (laneOf(e) + 0.5); };

        // Ticks and lanes.
        painter.setPen(palette().color(QPalette::Mid));
        const double step = m_span <= 0.2 ? 0.01 : m_span <= 2 ? 0.1 : 1.0;
        for (double t = std::ceil(begin / step) * step; t <= end; t += step) {
            painter.drawLine(QPointF(x(t), 18), QPointF(x(t), height()));
            painter.drawText(QPointF(x(t) + 2, 13),
                step < 1 ? QStringLiteral("%1 s").arg(t, 0, 'f', step < 0.1 ? 2 : 1)
                         : QStringLiteral("%1 s").arg(t, 0, 'f', 0));
        }
        painter.setPen(palette().color(QPalette::Text));
        for (std::size_t i = 0; i < lanesShown.size(); ++i) {
            const double top = 24 + laneHeight * static_cast<double>(i);
            painter.drawText(QRectF(6, top, left - 10, laneHeight),
                Qt::AlignVCenter | Qt::AlignLeft,
                lanesShown[i] < 0 ? VirtualMachineWindow::tr("Switches")
                                  : VirtualMachineWindow::tr("Board %1").arg(lanesShown[i]));
        }

        // The chain of the event chosen: what caused it, and what followed from it.
        std::set<uint64_t> chain;
        if (chosen) {
            chain.insert(chosen->seq);
            for (const Event* c = chosen; c && c->cause; c = state.event(c->cause)) {
                chain.insert(c->cause);
            }
            for (const Event* effect : state.effectsOf(chosen->seq)) {
                chain.insert(effect->seq);
            }
        }

        m_marks.clear();
        for (const Event& e : state.journal()) {
            if (e.t < begin || e.t > end) {
                continue;
            }
            const Event* cause = e.cause ? state.event(e.cause) : nullptr;
            if (cause && cause->t >= begin) {
                QPen pen(e.origin == Event::Origin::Game ? kGame : kOutputOn,
                    chain.count(e.seq) ? 2.5 : 1,
                    e.origin == Event::Origin::Game ? Qt::DashLine : Qt::SolidLine);
                painter.setPen(pen);
                painter.drawLine(QPointF(x(cause->t), y(*cause)), QPointF(x(e.t), y(e)));
            }
        }
        for (const Event& e : state.journal()) {
            if (e.t < begin || e.t > end) {
                continue;
            }
            const QPointF at(x(e.t), y(e));
            const double r = chain.count(e.seq) ? 6 : 4;
            QColor fill = eventColor(e);
            if (!e.on && e.kind != Event::Kind::Finding) {
                fill = fill.lighter(160);
            }
            painter.setPen(
                QPen(chain.count(e.seq) ? kFinding : palette().color(QPalette::Text), 1));
            painter.setBrush(fill);
            if (e.kind == Event::Kind::Switch) {
                painter.drawRect(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r));
            } else {
                painter.drawEllipse(at, r, r);
            }
            m_marks.push_back({ at, e.seq });
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (const uint64_t seq = markAt(event->position())) {
            const Event* e = m_window->state().event(seq);
            const std::vector<std::string> ids = e && m_window->map()
                ? m_window->map()->componentsOf(*e)
                : std::vector<std::string>();
            m_window->select(ids.empty() ? std::string() : ids.front(), seq);
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (const uint64_t seq = markAt(event->position())) {
            if (const Event* e = m_window->state().event(seq)) {
                QToolTip::showText(event->globalPosition().toPoint(),
                    QStringLiteral("%1  %2 s\n%3")
                            .arg(e->seq)
                            .arg(e->t, 0, 'f', 4)
                            .arg(describe(*e))
                        + (e->cause ? QStringLiteral("\n") + causeText(*e) : QString()),
                    this);
                return;
            }
        }
        QToolTip::hideText();
    }

private:
    uint64_t markAt(const QPointF& point) const
    {
        uint64_t best = 0;
        double distance = 9;
        for (const auto& [at, seq] : m_marks) {
            const double d = std::hypot(point.x() - at.x(), point.y() - at.y());
            if (d < distance) {
                distance = d;
                best = seq;
            }
        }
        return best;
    }

    VirtualMachineWindow* m_window;
    double m_span = 1.0;
    std::optional<double> m_frozen;
    std::vector<std::pair<QPointF, uint64_t>> m_marks;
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
        m_pause = new QCheckBox(VirtualMachineWindow::tr("Pause"));
        m_pause->setToolTip(
            VirtualMachineWindow::tr("Keeps the timeline where it is, to read it; the "
                                     "machine runs on."));
        m_span = new QComboBox;
        m_span->setAccessibleName(VirtualMachineWindow::tr("Time shown"));
        m_span->addItem(VirtualMachineWindow::tr("100 ms"), 0.1);
        m_span->addItem(VirtualMachineWindow::tr("1 s"), 1.0);
        m_span->addItem(VirtualMachineWindow::tr("10 s"), 10.0);
        m_span->setCurrentIndex(1);
        auto* legend = new QLabel(VirtualMachineWindow::tr(
            "Square: a switch. Dot: an output. Solid line: fired by the board itself; dashed: "
            "probably through the game."));
        legend->setWordWrap(true);
        bar->addWidget(m_pause);
        bar->addWidget(m_span);
        bar->addWidget(legend, 1);
        layout->addLayout(bar);
        auto* split = new QSplitter(Qt::Vertical, this);
        m_canvas = new TimelineCanvas(window, split);
        m_table = new QTreeWidget(split);
        m_table->setObjectName(QStringLiteral("journal"));
        m_table->setRootIsDecorated(false);
        m_table->setUniformRowHeights(true);
        m_table->setHeaderLabels(
            { VirtualMachineWindow::tr("seq"), VirtualMachineWindow::tr("Time"),
                VirtualMachineWindow::tr("Board · pin"), VirtualMachineWindow::tr("No."),
                VirtualMachineWindow::tr("Event"), VirtualMachineWindow::tr("Cause") });
        m_table->header()->setSectionResizeMode(4, QHeaderView::Stretch);
        split->addWidget(m_canvas);
        split->addWidget(m_table);
        split->setStretchFactor(0, 2);
        split->setStretchFactor(1, 3);
        layout->addWidget(split, 1);

        connect(m_span, &QComboBox::currentIndexChanged, this,
            [this](int) { m_canvas->setSpan(m_span->currentData().toDouble()); });
        connect(m_pause, &QCheckBox::toggled, this, [this](bool paused) {
            m_canvas->setFrozenAt(
                paused ? std::optional<double>(m_window->state().now()) : std::nullopt);
            if (!paused) {
                update();
            }
        });
        connect(m_table, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item) {
            const uint64_t seq = item->data(0, Qt::UserRole).toULongLong();
            const Event* e = m_window->state().event(seq);
            const std::vector<std::string> ids = e && m_window->map()
                ? m_window->map()->componentsOf(*e)
                : std::vector<std::string>();
            m_window->select(ids.empty() ? std::string() : ids.front(), seq);
        });
    }

    void clear()
    {
        m_table->clear();
        m_last = 0;
    }

    void update()
    {
        m_canvas->update();
        if (m_pause->isChecked()) {
            return;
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
                e.number >= 0 ? QString::number(e.number) : QString(), describe(e), causeText(e) });
            item->setData(0, Qt::UserRole, QVariant::fromValue<qulonglong>(e.seq));
            item->setForeground(4, eventColor(e).darker(130));
            m_table->addTopLevelItem(item);
        }
        while (m_table->topLevelItemCount() > 2000) {
            delete m_table->takeTopLevelItem(0);
        }
        if (!m_window->selectedEvent()) {
            m_table->scrollToBottom();
        }
    }

    [[nodiscard]] QTreeWidget* table() const { return m_table; }
    [[nodiscard]] TimelineCanvas* canvas() const { return m_canvas; }

private:
    VirtualMachineWindow* m_window;
    QCheckBox* m_pause = nullptr;
    QComboBox* m_span = nullptr;
    TimelineCanvas* m_canvas = nullptr;
    QTreeWidget* m_table = nullptr;
    uint64_t m_last = 0;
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
    m_benchTest->addItem(tr("Switch test"), QStringLiteral("--switch-test"));
    m_benchTest->addItem(tr("Coil test"), QStringLiteral("--coil-test"));
    m_benchTest->addItem(tr("Lamp test"), QStringLiteral("--lamp-test"));
    m_benchTest->addItem(tr("Flasher test"), QStringLiteral("--flasher-test"));
    m_benchTest->addItem(tr("LED string test"), QStringLiteral("--led-string-test"));
    m_startStop = new QPushButton(tr("Start"));
    m_startStop->setObjectName(QStringLiteral("startStop"));
    m_status = new QLabel;
    m_status->setObjectName(QStringLiteral("status"));
    bar->addWidget(new QLabel(tr("Mode")));
    bar->addWidget(m_mode);
    bar->addWidget(m_variant, 1);
    bar->addWidget(m_benchTest);
    bar->addWidget(m_startStop);
    bar->addWidget(m_status, 1);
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
    m_log->setPlaceholderText(tr("What ppuc-pinmame and the board simulator write."));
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
    connect(m_hold, &QPushButton::clicked, this, [this] { press(m_selected, true); });
    connect(m_open, &QPushButton::clicked, this, [this] {
        if (!m_selected.empty()) {
            Q_EMIT openRequested(m_selected);
        }
    });
    connect(m_findings, &QListWidget::itemClicked, this,
        [this](QListWidgetItem* item) { select(toUtf8(item->data(Qt::UserRole).toString())); });
    connect(m_session, &SimulatorSession::stateChanged, this, &VirtualMachineWindow::stateChanged);
    connect(m_session, &SimulatorSession::output, this,
        [this](const QString& line) { m_log->appendPlainText(line); });
    connect(m_session, &SimulatorSession::finished, this, [this](const QString& why) {
        m_log->appendPlainText(why);
        updateControls();
    });

    refresh();
    resize(1400, 900);
}

VirtualMachineWindow::~VirtualMachineWindow()
{
    m_session->stop();
}

const sim::MachineState& VirtualMachineWindow::state() const
{
    return m_session->state();
}

bool VirtualMachineWindow::running() const
{
    return m_session->running();
}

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
    if (!m_selected.empty() && !(m_resolved && m_resolved->find(m_selected))) {
        m_selected.clear();
        m_selectedEvent = 0;
    }
    m_wiring->rebuild(variant());
    m_playfield->rebuild();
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
    const QString simulator = findBoardSimulator(settings);
    const QString ppuc = findPpucPinmame(settings);
    if (simulator.isEmpty()) {
        QMessageBox::warning(this, tr("Virtual Machine"),
            tr("The board simulator, ppuc-io-sim, was not found beside ppuc-pinmame "
               "or on the PATH. ppuc's build.sh builds it into ppuc/sim/; io-boards' "
               "sim/build.sh builds it on its own."));
        return;
    }
    if (ppuc.isEmpty()) {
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
    QStringList oneRun;
    if (static_cast<Mode>(m_mode->currentData().toInt()) == Mode::Bench) {
        oneRun << m_benchTest->currentData().toString();
    }
    m_issues.clear();
    m_held.clear();
    m_selectedEvent = 0;
    const value::Value* door = model::fieldAt(game->game().fields, "ioBoards.coinDoorClosedSwitch");
    m_doorSwitch = door ? static_cast<int>(door->toInteger().value_or(0)) : 0;
    m_doorClosed = false;
    m_findings->clear();
    m_timeline->clear();
    m_log->clear();
    m_log->appendPlainText(tr("ppuc-io-sim: %1").arg(simulator));
    m_log->appendPlainText(tr("ppuc-pinmame: %1").arg(ppuc));
    if (!m_session->start(simulator, *folder, appExecutable(ppuc),
            ppucArguments(*folder, Connection::Boards, QString(), oneRun), &error)) {
        QMessageBox::critical(this, tr("Virtual Machine"), error);
        return;
    }
    Q_EMIT issuesChanged();
    updateControls();
}

void VirtualMachineWindow::stop()
{
    m_session->stop();
    m_held.clear();
    updateControls();
}

void VirtualMachineWindow::closeEvent(QCloseEvent* event)
{
    stop();
    QWidget::closeEvent(event);
}

void VirtualMachineWindow::select(const std::string& componentId, uint64_t seq)
{
    m_selected = componentId;
    m_selectedEvent = seq;
    m_playfield->update();
    m_wiring->update();
    m_timeline->canvas()->update();
    updateDetails();
}

void VirtualMachineWindow::press(const std::string& componentId, bool hold)
{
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
    m_playfield->update();
    m_wiring->update();
    m_timeline->update();
    if (running()) {
        const sim::Bus& bus = state.bus();
        int boards = 0;
        for (const auto& [address, board] : state.boards()) {
            boards += board.state == "running" ? 1 : 0;
        }
        m_status->setText(tr("Running: %1 boards, %2 frames/s, bus %3 %; %4")
                .arg(boards)
                .arg(bus.framesPerSecond, 0, 'f', 0)
                .arg(bus.wireLoad * 100, 0, 'f', 0)
                .arg(bus.host ? tr("ppuc-pinmame on the bus") : tr("waiting for ppuc-pinmame")));
    }
    if (m_map) {
        std::vector<validate::Issue> issues = sim::runIssues(state, *m_map);
        if (issues.size() != m_issues.size()) {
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
    if (!component) {
        m_details->setText(tr("<p>Click a switch to press it: on the playfield, in the wiring "
                              "(Alt-click), or choose it in the timeline. Shift-click or the "
                              "context menu holds it.</p><p>Every view shows the same run: what "
                              "you choose in one is chosen in the others.</p>"));
        return;
    }
    const sim::MachineState& state = m_session->state();
    QString text = QStringLiteral("<p><b>%1</b></p>")
                       .arg(ComponentEditor::componentLabel(*component).toHtmlEscaped());
    const auto [board, pin] = m_map ? m_map->boardPin(m_selected) : std::make_pair(-1, -1);
    if (board >= 0) {
        text += tr("<p>Board %1, GPIO %2</p>").arg(board).arg(pin);
    }
    if (running()) {
        const bool active = m_map && m_map->isActive(state, m_selected);
        text += QStringLiteral("<p>%1</p>")
                    .arg(number >= 0 ? (active ? tr("Closed now.") : tr("Open now."))
                                     : (active ? tr("On now.") : tr("Off now.")));
    }
    if (const Event* chosen = m_selectedEvent ? state.event(m_selectedEvent) : nullptr) {
        text += tr("<p>Event %1 at %2 s: %3</p>")
                    .arg(chosen->seq)
                    .arg(chosen->t, 0, 'f', 4)
                    .arg(describe(*chosen).toHtmlEscaped());
        if (chosen->cause) {
            text += tr("<p>Caused by: %1</p>").arg(causeText(*chosen).toHtmlEscaped());
        }
        const std::vector<const Event*> effects = state.effectsOf(chosen->seq);
        if (!effects.empty()) {
            text += tr("<p>What followed:</p><ul>");
            for (const Event* e : effects) {
                text += QStringLiteral("<li>+%1 ms: %2</li>")
                            .arg((e->t - chosen->t) * 1000, 0, 'f', 1)
                            .arg(describe(*e).toHtmlEscaped());
            }
            text += QStringLiteral("</ul>");
        }
    }
    m_details->setText(text);
}

} // namespace ppucconfig::app
