#pragma once

#include <QRectF>
#include <QWidget>

#include <functional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "runtime/WiringDiagram.h"

class QComboBox;
class QLabel;
class QPainter;
class QScrollArea;

namespace ppucconfig::app {

class WiringCanvas;

// Paints a sheet of the wiring diagram, its millimetres at the painter's scale.
void paintDiagramSheet(QPainter& painter, const runtime::DiagramSheet& sheet);
// The rectangle an item covers on its sheet, in millimetres: what a click or a highlight takes.
[[nodiscard]] QRectF diagramItemArea(const runtime::DiagramItem& item);

// The machine's wiring as an exploded drawing (runtime/WiringDiagram.h): the bus and the power
// between the boards, then every board with what is wired to it, in the wires' colors. A click
// on a wire enters its color on the device, a click on a device opens it. Export writes the
// sheets as SVG or as a PDF of one page each, to print and take to the machine.
class WiringDiagramWindow : public QWidget {
    Q_OBJECT

public:
    explicit WiringDiagramWindow(std::function<const model::Game*()> game, QWidget* parent = nullptr);

    void setEditHandler(std::function<void(edit::Command)> handler) { m_edit = std::move(handler); }
    // Draws the sheets again from the project as it is now.
    void refresh();
    [[nodiscard]] const std::vector<runtime::DiagramSheet>& sheets() const { return m_sheets; }
    [[nodiscard]] std::string variantId() const;

    bool exportSvg(const QString& path);
    bool exportPdf(const QString& path);
    // Enters a wire's color on a device: its cable color 0 or 1.
    void setWireColor(const std::string& id, int wire, const QString& color);

Q_SIGNALS:
    void openRequested(const std::string& id);

private:
    void clicked(const runtime::DiagramItem& item);
    void zoom(double factor);

    std::function<const model::Game*()> m_game;
    std::function<void(edit::Command)> m_edit;
    std::vector<runtime::DiagramSheet> m_sheets;
    QComboBox* m_variant = nullptr;
    QLabel* m_missing = nullptr;
    QScrollArea* m_scroll = nullptr;
    WiringCanvas* m_canvas = nullptr;
};

} // namespace ppucconfig::app
