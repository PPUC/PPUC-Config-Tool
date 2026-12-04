#pragma once

#include <QPixmap>
#include <QWidget>

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "edit/History.h"
#include "model/Game.h"
#include "runtime/Library.h"
#include "value/Value.h"

class QComboBox;
class QLabel;

namespace ppucconfig::app {

// A slide's picture with its markers, as ppuc draws them: a numbered ring on a target and an
// arrow to it, from where it starts (fromX/fromY) or from a side (pointer). Coordinates run 0 to
// 1 across the picture, so they survive it being scaled to any screen.
//
// Click to add a marker, drag one to move it, drag the dot at an arrow's start (or Alt-drag from
// the marker) for the arrow's direction and length;
// right-click one for its number, its side, or to delete it.
class SlideCanvas : public QWidget {
    Q_OBJECT

public:
    explicit SlideCanvas(QWidget* parent = nullptr);

    void setPicture(const QPixmap& picture);
    void setMarkers(value::Value markers);
    [[nodiscard]] const value::Value& markers() const { return m_markers; }

    // The marker at a point of the widget, or -1.
    [[nodiscard]] int markerAt(const QPointF& point) const;
    // The marker whose arrow starts at a point of the widget, or -1.
    [[nodiscard]] int arrowStartAt(const QPointF& point) const;
    // Where a marker's arrow starts, in the widget.
    [[nodiscard]] QPointF arrowStart(const value::Value& marker) const;
    // Where a 0..1 position of the picture is in the widget, and back.
    [[nodiscard]] QPointF toWidget(double x, double y) const;
    [[nodiscard]] QPointF toPicture(const QPointF& point) const;

    // The edits the mouse makes, for the tests too.
    void addMarker(double x, double y);
    void moveMarker(int index, double x, double y);
    void setArrowStart(int index, std::optional<QPointF> start);
    void setNumber(int index, std::optional<int> number);
    void setPointer(int index, const QString& pointer);
    void removeMarker(int index);

    [[nodiscard]] QSize sizeHint() const override { return {560, 380}; }

Q_SIGNALS:
    void markersEdited(const value::Value& markers);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    [[nodiscard]] QRectF pictureRect() const;
    [[nodiscard]] double handleRadius() const;
    void edited();

    QPixmap m_picture;
    value::Value m_markers = value::Value::list();
    int m_dragging = -1;
    bool m_draggingArrow = false;
    bool m_moved = false;
};

// The editor of a slide below its fields: the picture, chosen from the game's slide pictures or
// added from a file, and the canvas for its markers.
class SlideEditor : public QWidget {
    Q_OBJECT

public:
    SlideEditor(const model::Game* game, std::string slideId,
                std::function<void(edit::Command)> handler, QWidget* parent = nullptr);

    // Adds the file as a picture of the game's slides and gives it to this slide.
    bool usePictureFile(const std::filesystem::path& file);
    // A picture of the project's library: a slide picture as it is, any other copied to slides/.
    bool usePictureEntry(const runtime::LibraryEntry& entry);
    void usePicture(const std::string& name);

    [[nodiscard]] SlideCanvas* canvas() const { return m_canvas; }
    [[nodiscard]] QComboBox* pictures() const { return m_pictures; }

private:
    void emitEdit(edit::Command command);

    const model::Game* m_game;
    std::string m_id;
    std::function<void(edit::Command)> m_handler;
    QComboBox* m_pictures = nullptr;
    SlideCanvas* m_canvas = nullptr;
};

} // namespace ppucconfig::app
