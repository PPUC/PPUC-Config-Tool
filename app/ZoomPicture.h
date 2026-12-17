#pragma once

#include <QPixmap>
#include <QWidget>

#include <optional>

class QLabel;
class QPainter;

namespace ppucconfig::app {

// A picture fitted to the widget that zooms, for reading a scanned page: 1 is the whole picture,
// from kMinZoom up to kMaxZoom. Cmd/Ctrl with the wheel, or a pinch, zooms where the pointer is; while zoomed,
// the wheel or a drag with the middle button (or the left one, when it is not the widget's own)
// moves the picture. The playfield's canvas and the library's preview are such pictures.
class ZoomPicture : public QWidget {
    Q_OBJECT

public:
    explicit ZoomPicture(QWidget* parent = nullptr);

    // Shown fitted again, or, with `keepView`, at the zoom and place it had (the same picture
    // drawn anew, as after a change to what is on it).
    void setPicture(const QPixmap& picture, bool keepView = false);
    [[nodiscard]] const QPixmap& picture() const { return m_picture; }
    // Drawn where there is no picture.
    void setEmptyText(const QString& text);
    // A picture narrower than the widget at its left edge instead of in the middle (a tall
    // playfield beside its list).
    void setAlignLeft(bool left);
    // The picture mirrored left to right, as a playfield is seen from below. toWidget() and
    // toPicture() mirror with it: a point of the picture stays the point it is.
    void setMirrored(bool mirrored);
    [[nodiscard]] bool mirrored() const { return m_mirrored; }
    // A drag with the left button moves the picture too.
    void setLeftButtonPans(bool pans) { m_leftPans = pans; }

    [[nodiscard]] double zoom() const { return m_zoom; }
    // Around the widget's centre.
    void setZoom(double zoom);
    void zoomAt(double factor, const QPointF& at);
    // Moves the picture by a distance of the widget.
    void pan(const QPointF& by);
    // 1 is the whole picture fitted; below it the picture is smaller than the widget.
    static constexpr double kMinZoom = 0.25;
    static constexpr double kMaxZoom = 8.0;

    // A point of the picture, as fractions from its top left, on the widget, and back.
    [[nodiscard]] QPointF toWidget(double x, double y) const;
    [[nodiscard]] QPointF toPicture(const QPointF& point) const;

Q_SIGNALS:
    void zoomChanged(double zoom);

protected:
    // The picture fitted to the widget, and as it is drawn, zoomed and moved.
    [[nodiscard]] QRectF fittedRect() const;
    [[nodiscard]] QRectF pictureRect() const;
    // The background and the picture, or the empty text.
    void paintPicture(QPainter& painter);
    // A drag that moves the picture: started, continued or ended by the event. True when the
    // event was that.
    bool panPress(QMouseEvent* event);
    bool panMove(QMouseEvent* event);
    bool panRelease(QMouseEvent* event);

    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool event(QEvent* event) override;

private:
    // Keeps a zoomed picture covering the widget, and a fitted one centred.
    void clampOffset();

    QPixmap m_picture;
    QString m_emptyText;
    bool m_leftPans = false;
    bool m_alignLeft = false;
    bool m_mirrored = false;
    double m_zoom = 1.0;
    QPointF m_offset;
    std::optional<QPointF> m_panFrom;
};

// Buttons for a zoomable view: -, the zoom in percent, +, Fit. `zoomBy` multiplies the zoom
// (Fit: 0, the whole picture); `changed` is to be called with each new zoom.
class ZoomBar : public QWidget {
    Q_OBJECT

public:
    explicit ZoomBar(QWidget* parent = nullptr);
    void setZoom(double zoom);

Q_SIGNALS:
    // A factor; 0 for Fit.
    void zoomRequested(double factor);

private:
    QLabel* m_level = nullptr;
};

} // namespace ppucconfig::app
