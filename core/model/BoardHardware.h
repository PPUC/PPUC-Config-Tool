#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/Game.h"
#include "text/Message.h"

namespace ppucconfig::model {

// The PCB of a board type, from its hardware repository (github.com/PPUC/Hardware_<type>): the
// board outline on the KiCad layer Edge.Cuts, and the jumpers of the RS485 bus on it. The
// terminal blocks and connectors stand a little over the outline.
struct BoardHardware {
    std::string_view type;
    std::string_view url;
    // The outline, as the PCB is drawn in KiCad (rotation 0).
    double widthMm = 0;
    double heightMm = 0;
    // The jumper that puts the 120 Ohm termination resistor across A and B.
    std::string_view terminationJumper;
    // The jumpers of the bias resistors (A to 5 V, B to ground); empty when the type has none.
    std::string_view biasJumpers;
};

// The board type's PCB; nothing for a type the tool does not know.
[[nodiscard]] const BoardHardware* boardHardware(std::string_view type);

// Where a board is built in: under the playfield, in the cabinet's bottom, in the backbox.
// Project fields of a board, never written to the game folder: mount, busPosition, underside.
enum class BoardMount { Unknown, Playfield, Cabinet, Backbox };
[[nodiscard]] BoardMount boardMount(const Component& board);
// Where a board whose mount is not set is likely built in, by its name: "Playfield 2" under the
// playfield, "Cabinet" in the cabinet, "Backbox" or "Head" in the backbox; Unknown otherwise. A
// suggestion to show, not a value the project has.
[[nodiscard]] BoardMount suggestedMount(const Component& board);
[[nodiscard]] std::string_view mountValue(BoardMount mount);
// The board's place on the RS485 bus, 1 the first after the bus master; nothing when not set.
// It is the cable's order, which need not be the board's number (its address).
[[nodiscard]] std::optional<int> busPosition(const Component& board);

// Where a board sits where it is built in (the field underside, named for the first place the
// tool knew). Under the playfield: its centre as a playfield position (fractions of the width
// from the left and of the length from the flipper end, seen from above, as a device's
// position), its rotation in degrees as seen from below, counter-clockwise. In the cabinet's
// bottom (seen from above) and on the backbox's back wall (seen from the front): fractions of
// the area from its left and from its front or bottom edge as seen, the rotation
// counter-clockwise as seen.
struct UndersidePlacement {
    double x = 0;
    double y = 0;
    double rotation = 0;
};
[[nodiscard]] std::optional<UndersidePlacement> undersidePlacement(const Component& board);
[[nodiscard]] value::Value undersideValue(const UndersidePlacement& placement);

// The playfield's size in millimetres: the machine's fields playfieldSize.width and .length,
// else a WPC playfield's, 20.25 by 42 inches.
struct PlayfieldSize {
    double widthMm = 0;
    double lengthMm = 0;
    bool standard = false;
};
inline constexpr double kWpcPlayfieldWidthMm = 514.35;
inline constexpr double kWpcPlayfieldLengthMm = 1066.8;
[[nodiscard]] PlayfieldSize playfieldSize(const Game& game);

// The size of the area a board is built in, in millimetres, width by height as it is seen:
// the playfield's (playfieldSize()); the cabinet's bottom inside, cabinetSize.width and
// .length, else some 56 by 131 cm; the backbox's back wall, backboxSize.width and .height,
// else some 71 by 71 cm. `standard` when the machine sets none of the two.
struct AreaSize {
    double widthMm = 0;
    double heightMm = 0;
    bool standard = false;
};
inline constexpr double kCabinetWidthMm = 560;
inline constexpr double kCabinetLengthMm = 1310;
inline constexpr double kBackboxWidthMm = 710;
inline constexpr double kBackboxHeightMm = 710;
[[nodiscard]] AreaSize areaSize(const Game& game, BoardMount mount);

// A placement in fields: the map at `key` with x, y and rotation.
[[nodiscard]] std::optional<UndersidePlacement> placementAt(const value::Value& fields,
                                                            std::string_view key);

// The corners of the board's outline in its area, in order around it; the first two are the
// edge that is its top in KiCad. Under the playfield (and built in nowhere yet) as playfield
// positions (fractions, seen from above); in the cabinet and the backbox as fractions of the
// area as seen.
[[nodiscard]] std::vector<std::pair<double, double>> boardOutline(const Game& game,
                                                                   const Component& board,
                                                                   const UndersidePlacement& at);
// A box of a size in millimetres placed in an area, as boardOutline().
[[nodiscard]] std::vector<std::pair<double, double>>
outlineIn(const Game& game, BoardMount mount, double widthMm, double heightMm,
          const UndersidePlacement& at);

// The bus master: the machine's field rs485.master, "cpu" (the PPUC/CPU, which terminates and
// biases the start of the bus) or "usb" (a USB-RS485 adapter, with rs485.adapterResistors
// "none", "termination" or "bias").
enum class BusMaster { Unknown, Cpu, Usb };
[[nodiscard]] BusMaster busMaster(const Game& game);
// Where the bus master is: the machine's fields rs485.masterMount ("playfield", "cabinet",
// "backbox", or "outside": a USB-RS485 adapter at a PC beside the machine) and
// rs485.masterPlace, its placement there as a board's. Project fields, as a board's.
enum class MasterMount { Unknown, Playfield, Cabinet, Backbox, Outside };
[[nodiscard]] MasterMount masterMount(const Game& game);
[[nodiscard]] BoardMount masterArea(const Game& game);
[[nodiscard]] std::optional<UndersidePlacement> masterPlacement(const Game& game);
// The master drawn as a box: a PPUC/CPU some 100 by 70 mm (a Raspberry Pi's case), a
// USB-RS485 adapter some 60 by 25 mm.
[[nodiscard]] std::pair<double, double> masterSizeMm(BusMaster master);

// The bus cable's corners between two stops of the bus (the master: the machine's ID; a board:
// its ID), as the user laid it under Boards, from below: points in millimetres as the view
// shows them, from its top left (the playfield's left edge as seen from below). The machine's
// project field rs485.route, a list of {from, to, points: [{x, y}]}; no corners: straight.
[[nodiscard]] std::vector<std::pair<double, double>> busRoute(const Game& game, const std::string& from,
                                                              const std::string& to);
// rs485.route with the corners between the two stops replaced (none: the entry removed);
// nothing when no entry is left.
[[nodiscard]] std::optional<value::Value>
withBusRoute(const Game& game, const std::string& from, const std::string& to,
             const std::vector<std::pair<double, double>>& corners);

// The boards on the bus in the cable's order: the real boards with a bus position.
[[nodiscard]] std::vector<const Component*> busChain(const Game& game);

// What to set on the bus: a note for a board (its jumpers), or for the bus as a whole (board
// null: the master's end, boards not placed on the bus).
struct BusNote {
    const Component* board = nullptr;
    text::Message text;
    // Something to set, or missing, rather than to leave as it is.
    bool important = false;
};
[[nodiscard]] std::vector<BusNote> busNotes(const Game& game);

} // namespace ppucconfig::model
