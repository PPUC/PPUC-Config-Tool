#pragma once

#include <QPixmap>
#include <QPolygonF>
#include <QIcon>
#include <QWidget>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "ZoomPicture.h"
#include "edit/History.h"
#include "model/Game.h"
#include "runtime/Library.h"
#include "model/BoardHardware.h"
#include "wizard/PlayfieldDiagram.h"

class QPainter;

class QComboBox;
class QLabel;
class QPushButton;
class QToolButton;
class QCheckBox;
class QTreeWidget;
class QTreeWidgetItem;

namespace ppucconfig::app {

// A picture with dots on it, a dot per switch, lamp or coil, at fractions of the picture from its
// top left; the page maps the devices' playfield positions there. It zooms (ZoomPicture), and
// the dots keep their size.
class PlayfieldCanvas : public ZoomPicture {
    Q_OBJECT

public:
    // How a dot looks, by what it is: a lamp a round dot, a flasher a round dot with a ring
    // around it, a switch a square, an opto a diamond, a coil a hexagon.
    // A GI bulb a small sun, in its string's colour (giColor()).
    enum class Marker { Lamp, Flasher, Switch, Opto, Coil, Gi };
    // The colour of a GI string's bulbs (ppuc's number, 1 to 5).
    [[nodiscard]] static QColor giColor(int64_t string);

    struct Dot {
        std::string id;
        QString label;
        double x = 0;
        double y = 0;
        // The list entry it belongs to when that is a number with several devices: chosen
        // there, the dot is chosen too.
        std::string group;
        Marker marker = Marker::Lamp;
        // Shown for where it is, not to be moved: the devices beside the boards seen from below.
        bool faded = false;
        // Its fill in place of its kind's: a GI bulb's string colour.
        QColor color = QColor();
    };

    // A board under the playfield, seen from below: its outline as points of the picture
    // (fractions from its top left; the first two its top edge in KiCad), its centre.
    struct BoardBox {
        std::string id;
        QString label;
        QPolygonF outline;
        QPointF centre;
        // A short mark under it: the jumper that terminates the bus on the last board.
        QString badge;
        // The bus master (the PPUC/CPU or a USB-RS485 adapter), not a board.
        bool master = false;
        // Its place on the RS485 bus, in a small circle; 0: none.
        int bus = 0;
        // All about it, shown when the pointer rests on it: name, type, where, bus, jumpers.
        QString details;
    };
    // An area beside the playfield, seen from below, where boards are built in too: the
    // cabinet's bottom (seen from above) and the backbox's back wall (seen from the front). Its
    // rectangle as points of the picture, its name above it, and what is at its top and bottom
    // edge.
    struct Area {
        QRectF rect;
        QString title;
        QString top;
        QString bottom;
        // The cabinet: drawn with its walls, its legs' brackets and the coin door at the bottom.
        bool cabinet = false;
    };
    // A stop of the RS485 bus, in the cable's order: a placed board or bus master at its centre,
    // or one not placed with its name as a tag.
    struct BusStop {
        // The board's, empty for the bus master.
        std::string id;
        QPointF at;
        QString label;
        bool placed = false;
        // Shown when the pointer rests on its tag.
        QString details;
    };

    // A marker around a centre, `radius` its size; chosen, it is red.
    static void paintMarker(QPainter& painter, Marker marker, const QPointF& centre, double radius,
                            bool selected = false, const QColor& color = {});
    // The marker as the list shows it beside a device.
    [[nodiscard]] static QIcon markerIcon(Marker marker, const QColor& color = {});

    explicit PlayfieldCanvas(QWidget* parent = nullptr);

    void setDots(std::vector<Dot> dots);
    void setBoards(std::vector<BoardBox> boards, std::vector<BusStop> bus);
    // The areas beside the playfield, and where a small side view of the cabinet shows where
    // they are (an empty rectangle: none).
    void setAreas(std::vector<Area> areas, const QRectF& sideView = {});
    [[nodiscard]] const std::vector<Area>& areas() const { return m_areas; }
    // The playfield's share of the picture's width, for the markers' size: under Boards the
    // picture is the playfield with the cabinet beside it, the markers stay an insert's size.
    void setMarkerScale(double widthFraction);
    // The bus cable's corners, per connection between a stop and the next, as points of the
    // picture. Dragging the line makes a corner, dragging a corner moves it, a double-click or
    // the context menu takes it away (routeChanged()).
    void setRoute(std::vector<QPolygonF> route);
    [[nodiscard]] const std::vector<QPolygonF>& route() const { return m_route; }
    // The corner at a point of the widget, as its connection and its index there.
    [[nodiscard]] std::optional<std::pair<int, int>> routeCornerAt(const QPointF& point) const;
    // The connection whose line passes a point of the widget, and the index a corner made there
    // takes among its corners.
    [[nodiscard]] std::optional<std::pair<int, int>> routeLineAt(const QPointF& point) const;
    [[nodiscard]] const std::vector<BoardBox>& boards() const { return m_boards; }
    [[nodiscard]] const std::vector<BusStop>& bus() const { return m_bus; }
    // The board at a point of the widget, or -1.
    [[nodiscard]] int boardAt(const QPointF& point) const;
    // The board with a corner at a point of the widget, to turn it by, or -1.
    [[nodiscard]] int boardCornerAt(const QPointF& point) const;
    // Degrees a board has turned so far by its corner, counter-clockwise as shown; 0 when none
    // is turning.
    [[nodiscard]] double turningBy() const { return m_turningBoard >= 0 ? m_turnBy : 0; }
    void setSelected(const std::string& id);
    // A grid over the playfield, through its corners on the picture: columns A to J from the
    // left, rows 1 to 22 from the top arch (gridCell()).
    void setGrid(bool shown, const wizard::Corners& corners);
    [[nodiscard]] bool gridShown() const { return m_grid; }
    [[nodiscard]] const std::vector<Dot>& dots() const { return m_dots; }
    // Live, as the Virtual Machine shows it: dots are not dragged, and the context menu on a dot
    // is dotHeld() instead.
    void setLive(bool live) { m_live = live; }

    // A dot's radius on the widget: in proportion to the picture as it is shown.
    [[nodiscard]] double dotRadius() const;
    // The dot at a point of the widget, or -1.
    [[nodiscard]] int dotAt(const QPointF& point) const;

    [[nodiscard]] QSize sizeHint() const override { return {420, 640}; }

Q_SIGNALS:
    // A dot was clicked.
    void dotSelected(const std::string& id);
    // Live: the context menu was asked for on a dot.
    void dotHeld(const std::string& id);
    // A dot was dragged to a position.
    void dotMoved(const std::string& id, double x, double y);
    // The picture was clicked where there is no dot.
    void placeRequested(double x, double y);
    void openRequested(const std::string& id);
    void removeRequested(const std::string& id);
    // A board was dragged: its centre's new point of the picture.
    void boardMoved(const std::string& id, double x, double y);
    // A board turned by degrees (counter-clockwise, seen as shown), or to an angle.
    void boardRotated(const std::string& id, double degrees, bool relative);
    // The corners of a connection of the bus changed (connection: from stop `connection` to the
    // next), as points of the picture.
    void routeChanged(int connection, const QPolygonF& corners);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    bool event(QEvent* event) override;

private:
    void paintGrid(QPainter& painter);
    void paintBoards(QPainter& painter);
    void paintAreas(QPainter& painter);

    std::vector<Dot> m_dots;
    std::string m_selected;
    bool m_live = false;
    bool m_grid = false;
    wizard::Corners m_gridCorners = wizard::uprightCorners();
    int m_dragging = -1;
    bool m_moved = false;
    std::vector<BoardBox> m_boards;
    std::vector<BusStop> m_bus;
    std::vector<Area> m_areas;
    QRectF m_sideView;
    double m_markerScale = 1.0;
    std::vector<QPolygonF> m_route;
    // A corner being dragged: its connection and index; one made by this drag goes again when
    // the mouse did not move.
    int m_routeConnection = -1;
    int m_routeCorner = -1;
    bool m_routeMade = false;
    int m_draggingBoard = -1;
    QPointF m_dragFrom;
    // A board turned by a corner: its outline on the widget when grabbed, the pointer's angle
    // around its centre then, and how far it has turned.
    int m_turningBoard = -1;
    QPolygonF m_turnOutline;
    QPointF m_turnCentre;
    double m_turnFrom = 0;
    double m_turnBy = 0;
};

// Settings -> Playfield: the location pictures of the project (project/media/locations/) with the
// devices of a kind placed on them. Choose a device in the list and click the picture to place
// it; drag a dot to move it; right-click it to take it off or open it.
class PlayfieldPage : public QWidget {
    Q_OBJECT

public:
    // The playfield picture the live views draw on, null without one, and the playfield's corners
    // on it.
    struct Picture {
        QPixmap pixmap;
        wizard::Corners corners = wizard::uprightCorners();
    };
    [[nodiscard]] static Picture playfieldPicture(const model::Game& game);
    // Where a placed device is on that picture, as fractions from its top left.
    [[nodiscard]] static std::optional<QPointF> pointOf(const model::Component& component,
                                                        const wizard::Corners& corners);

    // Boards: the boards under the playfield, seen from below, with the RS485 bus.
    enum class Show { Switches, Lamps, Coils, All, Boards, Gi };

    // On a variant's page (`variantId`), its own playfield picture is shown first, and
    // From VPX Table... takes a picture for it.
    PlayfieldPage(const model::Game* game, std::function<void(edit::Command)> handler,
                  QWidget* parent = nullptr, std::string variantId = {});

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
    // Places a board, or the bus master (the machine's ID), with its centre at a point of the
    // picture, keeping its turn: under the playfield, in the cabinet or in the backbox, where
    // the point is, which is then where it is built in. Nothing takes it off.
    void placeBoard(const std::string& id, std::optional<QPointF> position);
    // Boards, from below: a point of an area (BoardMount::Playfield: a playfield position, the
    // cabinet's and the backbox's: fractions as seen) on the picture, and the area and its point
    // at a point of the picture; nothing beside the areas.
    [[nodiscard]] QPointF areaPoint(model::BoardMount area, double x, double y) const;
    [[nodiscard]] std::optional<std::pair<model::BoardMount, QPointF>> areaAt(const QPointF& point) const;
    // Stores the bus cable's corners between a stop and the next (model::busRoute()), as points
    // of the picture; none: straight again.
    void setBusRoute(int connection, const QPolygonF& corners);
    // Turns a placed board or bus master by degrees (counter-clockwise as seen), or to an angle.
    void turnBoard(const std::string& id, double degrees, bool relative);
    // The notes on the RS485 bus below the list, with the boards shown.
    [[nodiscard]] QLabel* busNotes() const { return m_busNotes; }
    // Stores the playfield from below for the picture shown (vpx::undersidePicture()), PNG.
    bool setUnderside(const std::string& png);
    // From the project's table without asking (knownTable()), another from their menus.
    [[nodiscard]] QToolButton* undersideButton() const { return m_undersideButton; }
    [[nodiscard]] QToolButton* fromTableButton() const { return m_fromTableButton; }
    // Sets Built in on the boards built in nowhere yet as their names suggest, one step.
    void takeSuggestedMounts();
    [[nodiscard]] QPushButton* suggestButton() const { return m_suggestButton; }

    [[nodiscard]] PlayfieldCanvas* canvas() const { return m_canvas; }
    // The devices by their number in the original game: one entry per number, the LEDs (or
    // outputs) sharing it below it.
    [[nodiscard]] QTreeWidget* devices() const { return m_devices; }
    [[nodiscard]] QCheckBox* grid() const { return m_gridBox; }
    // A device's marker: a flasher by its type or LED role, an opto by its board (an Opto_16)
    // or, for a matrix switch, by its own field opto (none: a switch).
    [[nodiscard]] static PlayfieldCanvas::Marker markerOf(const model::Game& game,
                                                          const model::Component& component);
    // The entry of a number with several devices: "#<kind>:<number>".
    [[nodiscard]] static std::string groupId(int kind, int64_t number);

Q_SIGNALS:
    void openRequested(const std::string& id);

private:
    void fill();
    // The boards and the bus, seen from below, after fill() has chosen the picture.
    void fillBoards(const std::string& selected);
    // Millimetres as Boards shows them (from the top left of the view) on the picture, and back.
    [[nodiscard]] QPointF shownToPicture(double x, double y) const;
    [[nodiscard]] QPointF pictureToShown(const QPointF& point) const;
    // A point of the picture shown under Boards as a point of the playfield's picture.
    [[nodiscard]] QPointF playfieldPicturePoint(const QPointF& point) const;
    // A picture's name in the list: the playfield pictures by whose they are.
    [[nodiscard]] QString pictureLabel(const std::string& path) const;
    // The variant's own playfield picture's path; empty on the machine's page.
    [[nodiscard]] std::string ownPicture() const;
    // A device's number on this page: on a variant's, an LED's number of the variant's own.
    [[nodiscard]] int64_t numberOf(const model::Component& component) const;
    [[nodiscard]] bool shows(const model::Component& component) const;
    [[nodiscard]] std::string selectedDevice() const;
    // The components an entry stands for: a group's, or the component itself.
    [[nodiscard]] std::vector<std::string> members(const std::string& id) const;
    [[nodiscard]] bool placed(const std::string& id);
    void cornerClicked(double x, double y);
    void updateCornerNote();
    void emitEdit(edit::Command command);

    const model::Game* m_game;
    std::function<void(edit::Command)> m_handler;
    Show m_show = Show::Switches;
    std::string m_variant;
    std::string m_picture;
    // The picture chosen in the list on this page.
    std::string m_chosen;
    // Playfield positions (x across, y from the flipper end up) as edited here, ahead of the
    // form being rebuilt.
    std::map<std::string, std::optional<QPointF>> m_positions;
    // Where the playfield is on the picture shown: its stored corners, else the whole picture.
    wizard::Corners m_corners = wizard::uprightCorners();
    bool m_hasCorners = false;
    // Boards, from below: the playfield's picture on the right of a wider one (shown mirrored,
    // on its left), the cabinet's bottom and the backbox beside it.
    struct BoardsLayout {
        bool active = false;
        wizard::Corners corners;
        // The playfield's picture in the wider one, as fractions of it.
        QRectF playfield;
        QRectF cabinet;
        QRectF backbox;
        // The picture's scale and size in pixels.
        double pxPerMm = 1;
        double width = 1;
        double height = 1;
    };
    BoardsLayout m_layout;
    // The stops of the bus as drawn, by ID (the master: the machine's), for its corners.
    std::vector<std::string> m_busIds;
    int m_cornerStep = -1;
    wizard::Corners m_newCorners;
    QLabel* m_cornerNote = nullptr;
    QLabel* m_busNotes = nullptr;
    QToolButton* m_undersideButton = nullptr;
    QToolButton* m_fromTableButton = nullptr;
    QPushButton* m_suggestButton = nullptr;
    QString m_knownTable;

    QComboBox* m_pictureBox = nullptr;
    QComboBox* m_showBox = nullptr;
    QTreeWidget* m_devices = nullptr;
    QCheckBox* m_gridBox = nullptr;
    std::map<std::string, std::vector<std::string>> m_groups;
    PlayfieldCanvas* m_canvas = nullptr;
};

} // namespace ppucconfig::app
