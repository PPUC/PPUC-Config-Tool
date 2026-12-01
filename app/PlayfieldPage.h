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

class QComboBox;
class QListWidget;

namespace ppucconfig::app {

// The playfield picture with the devices placed on it: a dot per switch, lamp or coil at the
// position it has (the component's "playfield": x and y from 0 to 1 across the picture).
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

Q_SIGNALS:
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

private:
    [[nodiscard]] QRectF pictureRect() const;

    QPixmap m_picture;
    std::vector<Dot> m_dots;
    std::string m_selected;
    int m_dragging = -1;
    bool m_moved = false;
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
    // Places a device; nothing takes it off.
    void place(const std::string& id, std::optional<QPointF> position);
    void selectDevice(const std::string& id);

    [[nodiscard]] PlayfieldCanvas* canvas() const { return m_canvas; }
    [[nodiscard]] QListWidget* devices() const { return m_devices; }

Q_SIGNALS:
    void openRequested(const std::string& id);

private:
    void fill();
    [[nodiscard]] bool shows(const model::Component& component) const;
    [[nodiscard]] std::string selectedDevice() const;
    void emitEdit(edit::Command command);

    const model::Game* m_game;
    std::function<void(edit::Command)> m_handler;
    Show m_show = Show::Switches;
    std::string m_picture;
    // Positions as edited here, ahead of the form being rebuilt.
    std::map<std::string, std::optional<QPointF>> m_positions;

    QComboBox* m_pictureBox = nullptr;
    QComboBox* m_showBox = nullptr;
    QListWidget* m_devices = nullptr;
    PlayfieldCanvas* m_canvas = nullptr;
};

} // namespace ppucconfig::app
