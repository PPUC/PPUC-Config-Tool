#pragma once

#include <string>
#include <vector>

#include "model/Game.h"

namespace ppucconfig::runtime {

// The machine's wiring as an exploded drawing: one sheet for the bus and the power between the
// boards, then one sheet per board with every connector and what is wired to it, in the wires'
// colors. It is drawn from io-boards.yaml as the generator makes it, as wiring.md is
// (runtime/Wiring.h), for the machine with one of its variants laid over it.
//
// A sheet is a list of plain shapes in millimetres, so that the tool can paint it (on screen, to
// a PDF) and write it as SVG from the same drawing.

// A wire's color as the manual writes it, base color first: "Wht-Org", "Red/Blk", "Gry Yel",
// "white-orange". The colors are #rrggbb; tracer is empty for a plain wire. known is false for
// an empty or an unknown name, which is drawn as a wire whose color is still to be entered.
struct WireColor {
    std::string name;
    std::string base;
    std::string tracer;
    bool known = false;
};
[[nodiscard]] WireColor wireColor(const std::string& name);

struct DiagramItem {
    enum class Kind { Line, Rect, Circle, Text, Wire };
    Kind kind = Kind::Line;
    // Line and Wire: from (x1, y1) to (x2, y2). Rect: the corners. Circle: the centre and the
    // radius in x2. Text: the anchor point in x1, y1 (the text's baseline).
    double x1 = 0;
    double y1 = 0;
    double x2 = 0;
    double y2 = 0;
    // #rrggbb; empty for none.
    std::string stroke = "#000000";
    std::string fill;
    double width = 0.3;
    bool dashed = false;
    // Wire: the color it is drawn in.
    WireColor color;
    // Text.
    std::string text;
    double size = 3;
    enum class Anchor { Start, Middle, End };
    Anchor anchor = Anchor::Start;
    bool bold = false;
    // What it shows, for the tool to open: a device's or a board's ID. With a wire, also which
    // of the device's cable colors it is (cableColors.0 or .1); -1 for none.
    std::string componentId;
    int wire = -1;
};

struct DiagramSheet {
    std::string title;
    double width = 0;
    double height = 0;
    std::vector<DiagramItem> items;
};

// The sheets of the wiring with the variant laid over the machine; the default variant's for an
// empty variantId, as io-boards.yaml is generated.
[[nodiscard]] std::vector<DiagramSheet> wiringDiagram(const model::Game& game,
                                                      const std::string& variantId = {});

// The sheets as one SVG file, one below the other, in millimetres.
[[nodiscard]] std::string wiringDiagramSvg(const std::vector<DiagramSheet>& sheets);

inline constexpr const char* kWiringDiagramFile = "wiring.svg";

} // namespace ppucconfig::runtime
