#include "ZoomPicture.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QPushButton>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace ppucconfig::app {

ZoomPicture::ZoomPicture(QWidget* parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ZoomPicture::setPicture(const QPixmap& picture, bool keepView)
{
    const bool keep = keepView && !m_picture.isNull() && picture.size() == m_picture.size();
    m_picture = picture;
    if (keep) {
        clampOffset();
    } else {
        m_zoom = 1.0;
        m_offset = QPointF();
    }
    Q_EMIT zoomChanged(m_zoom);
    update();
}

void ZoomPicture::setEmptyText(const QString& text)
{
    m_emptyText = text;
    update();
}

QRectF ZoomPicture::fittedRect() const
{
    const QRectF area = QRectF(rect()).adjusted(4, 4, -4, -4);
    // Without a picture, a playfield's shape.
    const QSizeF size = m_picture.isNull() ? QSizeF(1, 2) : QSizeF(m_picture.size());
    const QSizeF fitted = size.scaled(area.size(), Qt::KeepAspectRatio);
    return {area.center().x() - fitted.width() / 2, area.center().y() - fitted.height() / 2,
            fitted.width(), fitted.height()};
}

QRectF ZoomPicture::pictureRect() const
{
    const QRectF fitted = fittedRect();
    const QSizeF size = fitted.size() * m_zoom;
    double left = fitted.center().x() - size.width() / 2 + m_offset.x();
    double top = fitted.center().y() - size.height() / 2 + m_offset.y();
    if (m_alignLeft) {
        // At the top left while it is smaller than the widget; larger, it moves as centred.
        const QRectF area = QRectF(rect()).adjusted(4, 4, -4, -4);
        if (size.width() <= area.width()) {
            left = area.left();
        }
        if (size.height() <= area.height()) {
            top = area.top();
        }
    }
    return {left, top, size.width(), size.height()};
}

void ZoomPicture::setAlignLeft(bool left)
{
    m_alignLeft = left;
    update();
}

void ZoomPicture::setMirrored(bool mirrored)
{
    m_mirrored = mirrored;
    update();
}

QPointF ZoomPicture::toWidget(double x, double y) const
{
    const QRectF picture = pictureRect();
    const double across = m_mirrored ? 1.0 - x : x;
    return {picture.left() + across * picture.width(), picture.top() + y * picture.height()};
}

QPointF ZoomPicture::toPicture(const QPointF& point) const
{
    const QRectF picture = pictureRect();
    const double across = std::clamp((point.x() - picture.left()) / picture.width(), 0.0, 1.0);
    return {m_mirrored ? 1.0 - across : across,
            std::clamp((point.y() - picture.top()) / picture.height(), 0.0, 1.0)};
}

void ZoomPicture::clampOffset()
{
    const QRectF area = QRectF(rect()).adjusted(4, 4, -4, -4);
    const QSizeF size = fittedRect().size() * m_zoom;
    // How far the picture may move from the centre on each axis: as far as it is larger.
    const double x = std::max(0.0, (size.width() - area.width()) / 2);
    const double y = std::max(0.0, (size.height() - area.height()) / 2);
    m_offset = QPointF(std::clamp(m_offset.x(), -x, x), std::clamp(m_offset.y(), -y, y));
}

void ZoomPicture::setZoom(double zoom)
{
    zoomAt(zoom / m_zoom, QRectF(rect()).center());
}

void ZoomPicture::zoomAt(double factor, const QPointF& at)
{
    const double zoom = std::clamp(m_zoom * factor, kMinZoom, kMaxZoom);
    if (zoom == m_zoom) {
        return;
    }
    // The point of the picture under `at` stays there.
    const QRectF before = pictureRect();
    const QPointF fraction((at.x() - before.left()) / before.width(),
                           (at.y() - before.top()) / before.height());
    m_zoom = zoom;
    m_offset = QPointF();
    const QRectF centred = pictureRect();
    m_offset = at - QPointF(centred.left() + fraction.x() * centred.width(),
                            centred.top() + fraction.y() * centred.height());
    clampOffset();
    update();
    Q_EMIT zoomChanged(m_zoom);
}

void ZoomPicture::pan(const QPointF& by)
{
    m_offset += by;
    clampOffset();
    update();
}

void ZoomPicture::paintPicture(QPainter& painter)
{
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(0x20, 0x20, 0x20));
    const QRectF picture = pictureRect();
    if (m_picture.isNull()) {
        painter.setPen(QColor(0xa0, 0xa0, 0xa0));
        painter.drawRect(picture);
        painter.drawText(picture.adjusted(10, 10, -10, -10), Qt::AlignCenter | Qt::TextWordWrap,
                         m_emptyText);
    } else {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        if (m_mirrored) {
            painter.save();
            painter.translate(picture.left() + picture.right(), 0);
            painter.scale(-1, 1);
            painter.drawPixmap(picture, m_picture, QRectF(m_picture.rect()));
            painter.restore();
        } else {
            painter.drawPixmap(picture, m_picture, QRectF(m_picture.rect()));
        }
    }
}

void ZoomPicture::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    paintPicture(painter);
}

bool ZoomPicture::panPress(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton ||
        (m_leftPans && event->button() == Qt::LeftButton && m_zoom > 1.0)) {
        m_panFrom = event->position();
        setCursor(Qt::ClosedHandCursor);
        return true;
    }
    return false;
}

bool ZoomPicture::panMove(QMouseEvent* event)
{
    if (!m_panFrom) {
        return false;
    }
    pan(event->position() - *m_panFrom);
    m_panFrom = event->position();
    return true;
}

bool ZoomPicture::panRelease(QMouseEvent*)
{
    if (!m_panFrom) {
        return false;
    }
    m_panFrom.reset();
    unsetCursor();
    return true;
}

void ZoomPicture::mousePressEvent(QMouseEvent* event)
{
    panPress(event);
}

void ZoomPicture::mouseMoveEvent(QMouseEvent* event)
{
    panMove(event);
}

void ZoomPicture::mouseReleaseEvent(QMouseEvent* event)
{
    panRelease(event);
}

void ZoomPicture::wheelEvent(QWheelEvent* event)
{
    // Cmd on macOS is Qt's Control.
    if (event->modifiers() & Qt::ControlModifier) {
        zoomAt(std::pow(1.0015, event->angleDelta().y()), event->position());
        event->accept();
    } else if (m_zoom > 1.0) {
        const QPointF by = !event->pixelDelta().isNull() ? QPointF(event->pixelDelta())
                                                         : QPointF(event->angleDelta()) / 2.0;
        pan(by);
        event->accept();
    } else {
        event->ignore();
    }
}

bool ZoomPicture::event(QEvent* event)
{
    // A pinch on a trackpad.
    if (event->type() == QEvent::NativeGesture) {
        const auto* gesture = static_cast<QNativeGestureEvent*>(event);
        if (gesture->gestureType() == Qt::ZoomNativeGesture) {
            zoomAt(1.0 + gesture->value(), gesture->position());
            return true;
        }
    }
    return QWidget::event(event);
}

void ZoomPicture::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    clampOffset();
}

ZoomBar::ZoomBar(QWidget* parent)
    : QWidget(parent)
{
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    auto* out = new QPushButton(QStringLiteral("−"), this);
    out->setObjectName(QStringLiteral("zoomOut"));
    out->setToolTip(tr("Zoom out (Cmd/Ctrl and the mouse wheel, or a pinch)"));
    m_level = new QLabel(QStringLiteral("100 %"), this);
    m_level->setObjectName(QStringLiteral("zoomLevel"));
    m_level->setMinimumWidth(48);
    m_level->setAlignment(Qt::AlignCenter);
    auto* in = new QPushButton(QStringLiteral("+"), this);
    in->setObjectName(QStringLiteral("zoomIn"));
    in->setToolTip(tr("Zoom in (Cmd/Ctrl and the mouse wheel, or a pinch); move the picture "
                      "with the wheel or the middle mouse button"));
    auto* fit = new QPushButton(tr("Fit"), this);
    fit->setObjectName(QStringLiteral("zoomFit"));
    fit->setToolTip(tr("The whole picture"));
    for (QPushButton* button : {out, in}) {
        button->setFixedWidth(button->sizeHint().height() + 8);
    }
    connect(out, &QPushButton::clicked, this, [this] { Q_EMIT zoomRequested(1 / 1.5); });
    connect(in, &QPushButton::clicked, this, [this] { Q_EMIT zoomRequested(1.5); });
    connect(fit, &QPushButton::clicked, this, [this] { Q_EMIT zoomRequested(0); });
    row->addWidget(out);
    row->addWidget(m_level);
    row->addWidget(in);
    row->addWidget(fit);
}

void ZoomBar::setZoom(double zoom)
{
    m_level->setText(QStringLiteral("%1 %").arg(std::lround(zoom * 100)));
}

} // namespace ppucconfig::app
