#include "WiringDiagramWindow.h"

#include <QComboBox>
#include <QFileDialog>
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPushButton>
#include <QScrollArea>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <optional>

#include <QFile>
#include <QLineEdit>
#include "model/Game.h"
#include "runtime/Variants.h"

namespace ppucconfig::app {

using runtime::DiagramItem;
using runtime::DiagramSheet;
using value::Value;

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return {bytes.constData(), static_cast<std::size_t>(bytes.size())};
}

constexpr double kGap = 10;

QColor color(const std::string& hex)
{
    return hex.empty() ? QColor(Qt::transparent) : QColor(fromUtf8(hex));
}

// Text is drawn at a font of 100 units scaled down to its size: a pixel size is a whole number.
QFont diagramFont(bool bold)
{
    QFont font(QStringLiteral("Helvetica"));
    font.setStyleHint(QFont::SansSerif);
    font.setPixelSize(100);
    font.setBold(bold);
    return font;
}

double textWidth(const DiagramItem& item)
{
    return QFontMetricsF(diagramFont(item.bold)).horizontalAdvance(fromUtf8(item.text)) * item.size / 100;
}

// The item's area in millimetres, for a click.
QRectF area(const DiagramItem& item)
{
    switch (item.kind) {
    case DiagramItem::Kind::Text: {
        const double width = textWidth(item);
        double left = item.x1;
        if (item.anchor == DiagramItem::Anchor::Middle) {
            left -= width / 2;
        } else if (item.anchor == DiagramItem::Anchor::End) {
            left -= width;
        }
        return {left - 0.5, item.y1 - item.size - 0.5, width + 1, item.size + 1.5};
    }
    case DiagramItem::Kind::Wire:
    case DiagramItem::Kind::Line:
        return QRectF(QPointF(item.x1, item.y1), QPointF(item.x2, item.y2)).normalized().adjusted(-0.5, -1.5, 0.5, 1.5);
    case DiagramItem::Kind::Rect:
        return QRectF(QPointF(item.x1, item.y1), QPointF(item.x2, item.y2)).normalized();
    case DiagramItem::Kind::Circle:
        return {item.x1 - item.x2, item.y1 - item.x2, 2 * item.x2, 2 * item.x2};
    }
    return {};
}

} // namespace

void paintDiagramSheet(QPainter& painter, const DiagramSheet& sheet)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor(0xcc, 0xcc, 0xcc), 0.3));
    painter.setBrush(Qt::white);
    painter.drawRect(QRectF(0, 0, sheet.width, sheet.height));
    for (const DiagramItem& item : sheet.items) {
        QPen pen(color(item.stroke), item.width);
        pen.setCapStyle(Qt::FlatCap);
        if (item.dashed) {
            pen.setDashPattern({1.5 / item.width, 1 / item.width});
        }
        const QLineF line(item.x1, item.y1, item.x2, item.y2);
        switch (item.kind) {
        case DiagramItem::Kind::Line:
            painter.setPen(pen);
            painter.drawLine(line);
            break;
        case DiagramItem::Kind::Wire: {
            if (!item.color.known) {
                QPen blank(QColor(0x8c, 0x8c, 0x8c), 0.5);
                blank.setCapStyle(Qt::FlatCap);
                blank.setDashPattern({1.5 / 0.5, 1 / 0.5});
                painter.setPen(blank);
                painter.drawLine(line);
                break;
            }
            QPen outline(QColor(0x1a, 0x1a, 0x1a), item.width + 0.3);
            outline.setCapStyle(Qt::FlatCap);
            painter.setPen(outline);
            painter.drawLine(line);
            QPen base(color(item.color.base), item.width);
            base.setCapStyle(Qt::FlatCap);
            painter.setPen(base);
            painter.drawLine(line);
            if (!item.color.tracer.empty()) {
                const double width = item.width * 0.45;
                QPen tracer(color(item.color.tracer), width);
                tracer.setCapStyle(Qt::FlatCap);
                tracer.setDashPattern({2.5 / width, 1.5 / width});
                painter.setPen(tracer);
                painter.drawLine(line);
            }
            break;
        }
        case DiagramItem::Kind::Rect:
            painter.setPen(pen);
            painter.setBrush(item.fill.empty() ? QBrush(Qt::NoBrush) : QBrush(color(item.fill)));
            painter.drawRect(QRectF(QPointF(item.x1, item.y1), QPointF(item.x2, item.y2)).normalized());
            break;
        case DiagramItem::Kind::Circle:
            painter.setPen(pen);
            painter.setBrush(item.fill.empty() ? QBrush(Qt::NoBrush) : QBrush(color(item.fill)));
            painter.drawEllipse(QPointF(item.x1, item.y1), item.x2, item.x2);
            break;
        case DiagramItem::Kind::Text: {
            painter.save();
            const double width = textWidth(item);
            double x = item.x1;
            if (item.anchor == DiagramItem::Anchor::Middle) {
                x -= width / 2;
            } else if (item.anchor == DiagramItem::Anchor::End) {
                x -= width;
            }
            painter.translate(x, item.y1);
            painter.scale(item.size / 100, item.size / 100);
            painter.setFont(diagramFont(item.bold));
            painter.setPen(color(item.stroke));
            painter.drawText(QPointF(0, 0), fromUtf8(item.text));
            painter.restore();
            break;
        }
        }
    }
    painter.restore();
}

// The sheets one below the other, at a zoom.
QRectF diagramItemArea(const runtime::DiagramItem& item)
{
    return area(item);
}

class WiringCanvas : public QWidget {
public:
    WiringCanvas(WiringDiagramWindow* window, QWidget* parent)
        : QWidget(parent)
        , m_window(window)
    {
        setMouseTracking(true);
        setObjectName(QStringLiteral("wiringCanvas"));
    }

    double scale() const { return m_scale; }
    void setScale(double scale)
    {
        m_scale = std::clamp(scale, 1.0, 12.0);
        updateSize();
    }

    void updateSize()
    {
        double width = 0;
        double height = 0;
        for (const DiagramSheet& sheet : m_window->sheets()) {
            width = std::max(width, sheet.width);
            height += sheet.height + kGap;
        }
        setFixedSize(static_cast<int>(width * m_scale) + 1, static_cast<int>(height * m_scale) + 1);
        update();
    }

    // The item at a point of the widget that shows something to open or enter.
    const DiagramItem* itemAt(const QPointF& point) const
    {
        double offset = 0;
        const QPointF at = point / m_scale;
        for (const DiagramSheet& sheet : m_window->sheets()) {
            if (at.y() >= offset && at.y() < offset + sheet.height) {
                const QPointF local(at.x(), at.y() - offset);
                const DiagramItem* found = nullptr;
                for (const DiagramItem& item : sheet.items) {
                    if (!item.componentId.empty() && area(item).contains(local)) {
                        // A wire over the box it ends at.
                        if (!found || item.wire >= 0) {
                            found = &item;
                        }
                    }
                }
                return found;
            }
            offset += sheet.height + kGap;
        }
        return nullptr;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().window());
        painter.scale(m_scale, m_scale);
        for (const DiagramSheet& sheet : m_window->sheets()) {
            paintDiagramSheet(painter, sheet);
            painter.translate(0, sheet.height + kGap);
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const DiagramItem* item = itemAt(event->position());
        setCursor(item ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (item && item->wire >= 0) {
            QToolTip::showText(event->globalPosition().toPoint(),
                               item->color.name.empty() ? WiringDiagramWindow::tr("Click to enter the wire's color")
                                                        : WiringDiagramWindow::tr("Click to change the wire's color"),
                               this);
        } else if (item) {
            QToolTip::showText(event->globalPosition().toPoint(), WiringDiagramWindow::tr("Click to open it"), this);
        } else {
            QToolTip::hideText();
        }
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) {
            return;
        }
        if (const DiagramItem* item = itemAt(event->position())) {
            const DiagramItem copy = *item;
            m_click(copy);
        }
    }

public:
    std::function<void(const DiagramItem&)> m_click;

private:
    WiringDiagramWindow* m_window;
    double m_scale = 3;
};

WiringDiagramWindow::WiringDiagramWindow(std::function<const model::Game*()> game, QWidget* parent)
    : QWidget(parent, Qt::Window)
    , m_game(std::move(game))
{
    setObjectName(QStringLiteral("wiringDiagram"));
    setAttribute(Qt::WA_DeleteOnClose);
    auto* layout = new QVBoxLayout(this);
    auto* bar = new QHBoxLayout;
    m_variant = new QComboBox(this);
    m_variant->setObjectName(QStringLiteral("wiringVariant"));
    m_variant->setToolTip(tr("The variant laid over the machine, as its io-boards.yaml is generated."));
    bar->addWidget(m_variant);
    m_missing = new QLabel(this);
    m_missing->setObjectName(QStringLiteral("wiringMissing"));
    bar->addWidget(m_missing, 1);
    auto* smaller = new QPushButton(tr("Zoom Out"), this);
    auto* larger = new QPushButton(tr("Zoom In"), this);
    auto* svg = new QPushButton(tr("Export SVG..."), this);
    auto* pdf = new QPushButton(tr("Export PDF..."), this);
    for (QPushButton* button : {smaller, larger, svg, pdf}) {
        bar->addWidget(button);
    }
    layout->addLayout(bar);
    m_scroll = new QScrollArea(this);
    m_canvas = new WiringCanvas(this, m_scroll);
    m_canvas->m_click = [this](const DiagramItem& item) { clicked(item); };
    m_scroll->setWidget(m_canvas);
    m_scroll->setAlignment(Qt::AlignHCenter);
    layout->addWidget(m_scroll, 1);

    connect(m_variant, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    connect(smaller, &QPushButton::clicked, this, [this] { zoom(1 / 1.25); });
    connect(larger, &QPushButton::clicked, this, [this] { zoom(1.25); });
    connect(svg, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(this, tr("Export Wiring Diagram"),
                                                          QString::fromLatin1(runtime::kWiringDiagramFile),
                                                          tr("SVG (*.svg)"));
        if (!path.isEmpty()) {
            exportSvg(path);
        }
    });
    connect(pdf, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(this, tr("Export Wiring Diagram"),
                                                          QStringLiteral("wiring.pdf"), tr("PDF (*.pdf)"));
        if (!path.isEmpty()) {
            exportPdf(path);
        }
    });
    resize(1200, 850);
    refresh();
}

std::string WiringDiagramWindow::variantId() const
{
    return toUtf8(m_variant->currentData().toString());
}

void WiringDiagramWindow::refresh()
{
    const model::Game* game = m_game();
    if (!game) {
        close();
        return;
    }
    setWindowTitle(tr("Wiring Diagram of %1").arg(fromUtf8(game->title())));
    // The variants, keeping the one chosen.
    const QString chosen = m_variant->currentData().toString();
    {
        const QSignalBlocker block(m_variant);
        m_variant->clear();
        for (const model::Component* variant : runtime::variants(*game)) {
            m_variant->addItem(fromUtf8(model::textField(variant->fields, "title")), fromUtf8(variant->id));
        }
        const int index = m_variant->findData(chosen);
        if (index >= 0) {
            m_variant->setCurrentIndex(index);
        } else if (const model::Component* fallback = runtime::defaultVariant(*game)) {
            m_variant->setCurrentIndex(m_variant->findData(fromUtf8(fallback->id)));
        }
        m_variant->setVisible(m_variant->count() > 0);
    }
    m_sheets = runtime::wiringDiagram(*game, variantId());
    int missing = 0;
    for (const DiagramSheet& sheet : m_sheets) {
        for (const DiagramItem& item : sheet.items) {
            missing += item.kind == DiagramItem::Kind::Wire && item.wire >= 0 && !item.color.known;
        }
    }
    m_missing->setText(missing ? tr("%n wire color(s) to enter: click a blank wire.", nullptr, missing)
                               : tr("Every wire has its color."));
    m_canvas->updateSize();
}

void WiringDiagramWindow::zoom(double factor)
{
    m_canvas->setScale(m_canvas->scale() * factor);
}

void WiringDiagramWindow::clicked(const DiagramItem& item)
{
    if (item.wire < 0) {
        Q_EMIT openRequested(item.componentId);
        return;
    }
    bool ok = false;
    const QString color = QInputDialog::getText(
        this, tr("Wire Color"),
        tr("The wire's color as the manual writes it, base color first (Gry-Yel); empty for none:"),
        QLineEdit::Normal, fromUtf8(item.color.name), &ok);
    if (ok) {
        setWireColor(item.componentId, item.wire, color);
    }
}

void WiringDiagramWindow::setWireColor(const std::string& id, int wire, const QString& color)
{
    const model::Game* game = m_game();
    const model::Component* device = game ? game->find(id) : nullptr;
    if (!device || !m_edit || wire < 0 || wire > 1) {
        return;
    }
    // Both places, as the device's form keeps them, so that the second stays the second.
    std::string colors[2];
    if (const Value* list = device->fields.find("cableColors"); list && list->isList()) {
        for (std::size_t i = 0; i < 2 && i < list->items().size(); ++i) {
            colors[i] = list->items()[i].text();
        }
    }
    colors[wire] = toUtf8(color.trimmed());
    std::optional<Value> list;
    if (!colors[0].empty() || !colors[1].empty()) {
        list = Value::list();
        list->push(Value::string(colors[0]));
        list->push(Value::string(colors[1]));
    }
    m_edit(edit::setField(*game, id, "cableColors", std::move(list)));
}

bool WiringDiagramWindow::exportSvg(const QString& path)
{
    QFile file(path);
    const std::string svg = runtime::wiringDiagramSvg(m_sheets);
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(svg.data(), static_cast<qint64>(svg.size())) != static_cast<qint64>(svg.size())) {
        QMessageBox::warning(this, tr("Cannot Save"), file.errorString());
        return false;
    }
    return true;
}

bool WiringDiagramWindow::exportPdf(const QString& path)
{
    if (m_sheets.empty()) {
        return false;
    }
    QPdfWriter writer(path);
    writer.setTitle(windowTitle());
    writer.setCreator(QStringLiteral("PPUC Config Tool"));
    writer.setResolution(300);
    writer.setPageMargins(QMarginsF(0, 0, 0, 0));
    // A page per sheet, as large as the sheet.
    auto pageOf = [](const DiagramSheet& sheet) {
        return QPageSize(QSizeF(sheet.width, sheet.height), QPageSize::Millimeter, QString(),
                         QPageSize::ExactMatch);
    };
    writer.setPageSize(pageOf(m_sheets.front()));
    QPainter painter;
    if (!painter.begin(&writer)) {
        QMessageBox::warning(this, tr("Cannot Save"), tr("Cannot write %1.").arg(path));
        return false;
    }
    const double scale = writer.resolution() / 25.4;
    for (std::size_t i = 0; i < m_sheets.size(); ++i) {
        if (i > 0) {
            writer.setPageSize(pageOf(m_sheets[i]));
            writer.newPage();
        }
        painter.save();
        painter.scale(scale, scale);
        paintDiagramSheet(painter, m_sheets[i]);
        painter.restore();
    }
    painter.end();
    return true;
}

} // namespace ppucconfig::app
