#pragma once

#include <QPixmap>
#include <QWidget>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "runtime/Library.h"
#include "wizard/PlayfieldDiagram.h"

class QComboBox;
class QLabel;
class QListWidget;

namespace ppucconfig::app {

// A picture with dots on it, a dot per switch, lamp or coil, at fractions of the picture from its
// top left; the page maps the devices' playfield positions there.
class PlayfieldCanvas : public QWidget {
    Q_OBJECT

public:
    struct Dot {
        std::string id;
        QString label;
        double x = 0;
        double y = 0;
    };

    explicit PlayfieldCanvas(QWidget* parent = nullptr);

    void setPicture(const QPixmap& picture);
    void setDots(std::vector<Dot> dots);
    void setSelected(const std::string& id);
    [[nodiscard]] const std::vector<Dot>& dots() const { return m_dots; }

    [[nodiscard]] QPointF toWidget(double x, double y) const;
    [[nodiscard]] QPointF toPicture(const QPointF& point) const;
    // The dot at a point of the widget, or -1.
    [[nodiscard]] int dotAt(const QPointF& point) const;

    [[nodiscard]] QSize sizeHint() const override { return {420, 640}; }

    // Zoomed in for reading a scanned page: 1 is the picture fitted to the widget, up to 8.
    // Cmd/Ctrl with the wheel, or a pinch, zooms where the pointer is; the wheel or a drag with
    // the middle button moves the picture while it is zoomed.
    [[nodiscard]] double zoom() const { return m_zoom; }
    // Around the widget's centre.
    void setZoom(double zoom);
    void zoomAt(double factor, const QPointF& at);
    // Moves the picture by a distance of the widget.
    void pan(const QPointF& by);
    static constexpr double kMaxZoom = 8.0;

Q_SIGNALS:
    void zoomChanged(double zoom);
    // A dot was clicked.
    void dotSelected(const std::string& id);
    // A dot was dragged to a position.
    void dotMoved(const std::string& id, double x, double y);
    // The picture was clicked where there is no dot.
    void placeRequested(double x, double y);
    void openRequested(const std::string& id);
    void removeRequested(const std::string& id);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool event(QEvent* event) override;

private:
    // The picture fitted to the widget, and as it is drawn, zoomed and moved.
    [[nodiscard]] QRectF fittedRect() const;
    [[nodiscard]] QRectF pictureRect() const;
    // Keeps a zoomed picture covering the widget, and a fitted one centred.
    void clampOffset();

    QPixmap m_picture;
    std::vector<Dot> m_dots;
    std::string m_selected;
    int m_dragging = -1;
    bool m_moved = false;
    double m_zoom = 1.0;
    QPointF m_offset;
    // A drag with the middle button: where it was last.
    std::optional<QPointF> m_panFrom;
};

// Settings -> Playfield: the location pictures of the project (project/media/locations/) with the
// devices of a kind placed on them. Choose a device in the list and click the picture to place
// it; drag a dot to move it; right-click it to take it off or open it.
class PlayfieldPage : public QWidget {
    Q_OBJECT

public:
    enum class Show { Switches, Lamps, Coils, All };

    PlayfieldPage(const model::Game* game, std::function<void(edit::Command)> handler,
                  QWidget* parent = nullptr);

    void setShow(Show show);
    // The project's pictures, as project/media/ paths.
    [[nodiscard]] std::vector<std::string> pictures() const;
    void usePicture(const std::string& path);
    // Adds a file as a location picture of the project.
    bool addPicture(const std::filesystem::path& file);
    // A picture of the project's library: one of the project's own as it is, any other copied
    // to the project's location pictures.
    bool addPicture(const runtime::LibraryEntry& entry);
    // Places a device at a point of the picture (fractions from its top left); nothing takes it
    // off. Stored as a playfield position, through the picture's corners.
    void place(const std::string& id, std::optional<QPointF> position);
    // The next four clicks on the picture are the playfield's corners: flipper left, flipper
    // right, far right, far left.
    void startSettingCorners();
    [[nodiscard]] bool settingCorners() const { return m_cornerStep >= 0; }
    void selectDevice(const std::string& id);

    [[nodiscard]] PlayfieldCanvas* canvas() const { return m_canvas; }
    [[nodiscard]] QListWidget* devices() const { return m_devices; }

Q_SIGNALS:
    void openRequested(const std::string& id);

private:
    void fill();
    [[nodiscard]] bool shows(const model::Component& component) const;
    [[nodiscard]] std::string selectedDevice() const;
    void cornerClicked(double x, double y);
    void updateCornerNote();
    void emitEdit(edit::Command command);

    const model::Game* m_game;
    std::function<void(edit::Command)> m_handler;
    Show m_show = Show::Switches;
    std::string m_picture;
    // Playfield positions (x across, y from the flipper end up) as edited here, ahead of the
    // form being rebuilt.
    std::map<std::string, std::optional<QPointF>> m_positions;
    // Where the playfield is on the picture shown: its stored corners, else the whole picture.
    wizard::Corners m_corners = wizard::uprightCorners();
    bool m_hasCorners = false;
    int m_cornerStep = -1;
    wizard::Corners m_newCorners;
    QLabel* m_cornerNote = nullptr;

    QComboBox* m_pictureBox = nullptr;
    QComboBox* m_showBox = nullptr;
    QListWidget* m_devices = nullptr;
    PlayfieldCanvas* m_canvas = nullptr;
};

} // namespace ppucconfig::app
