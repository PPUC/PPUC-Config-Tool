#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "edit/History.h"
#include "model/Game.h"
#include "text/Message.h"
#include "wizard/PlayfieldDiagram.h"

namespace ppucconfig::vpx {

// The playfield picture and where the switches, lamps, flashers and coils are, taken from a
// finished Visual Pinball X table, for the playfield page (app/PlayfieldPage.h) and through it
// the tests of ppuc (runtime/RuntimePart.h, playfield/playfield.yaml).
//
// The table is read as VPX's -Convert writes it unpacked into a folder: table.json (the
// playfield's bounds and the name of its picture), parts/<name>.json (one per part, "$type" and
// its "center", "position" or "dragpoints"), collections/, images/ and script.vbs. VPX does the
// reading of the .vpx itself, so its raw bitmaps and WebP need nothing of ours.
//
// The playfield picture covers exactly the table's bounds, flippers at the bottom: a position
// is ((x - left) / (right - left), (bottom - y) / (bottom - top)), as the playfield field has
// it (x across, y from the flipper end up).
//
// What a part is to the machine comes from the script first, then from its name:
// - lamps: "Set Lights(62) = l62", "Lights(62) = Array(a, b)", "Lampz.MassAssign 62, a", the
//   timer interval of the lights vpmMapLights maps; else a light called l62, L62, lamp62 or
//   light62, with or without a suffix (l62a). The lights without a suffix win over those with.
// - switches: a part (walls and rubbers too) whose _Hit (_Slingshot, _Spin, _Dropped) handler sets
//   Controller.Switch(15) or pulses switch 15; else a trigger, kicker, target, spinner, bumper or
//   gate called sw15, s15 or switch15.
// - flashers and coils: SolCallback(17) = "Name": the lights, flashers and, without either, the
//   primitives the sub Name refers to are flasher 17; the kickers, gates, bumpers, flippers and
//   plungers it refers to coil 17. "Part.SolOut" is coil 17 itself. Else a light or flasher
//   called f17 or flasher17 is flasher 17, a kicker, gate, bumper, flipper or plunger called
//   sol17, solenoid17 or coil17 coil 17.
// A device of several parts is where their middle is.

enum class DeviceKind {
    Switch,
    Lamp,
    Flasher,
    Coil,
};

// A part of the table, where it is on the playfield.
struct TablePart {
    std::string name;
    // Its "$type": light, trigger, kicker, ...
    std::string type;
    wizard::Point position;
};

// A device of the machine as the table has it.
struct TableDevice {
    DeviceKind kind = DeviceKind::Lamp;
    int number = 0;
    // The parts it was found in, by name.
    std::vector<std::string> parts;
    wizard::Point position;
    // Whether the script said so (true) or the parts' names (false).
    bool fromScript = false;
    // The best name the table gives it, as spelled there: a solenoid's callback ("SolTrough"),
    // else the part whose handler or name found it.
    std::string name = {};
    // Its parts' "$type", in the order of `parts`.
    std::vector<std::string> partTypes = {};
};

// The general illumination of a table, for placing a game's GI LEDs (LEDs in the role gi, their
// number the GI string: the WPC GI number + 1, as ppuc counts them).
//
// - The table's GI strings are its collections the GI callback switches (GiCallback,
//   GiCallback2): a Select Case on the WPC GI number whose cases name a collection ("Case 4: For
//   Each xx In GIString1"); collections with GI in their name are GI strings without a number;
//   lights called gi12 in no such collection are a group of their own, without a number.
// - A bulb is a light of a string on the playfield; the lights of one string closer than a bulb's
//   width (vpx::distance() 0.016) are one bulb, at their middle: a bulb and its glow.
// - An effect, not a bulb: a light of 300 table units' reach or more, unless a bulb's light is
//   at its place. Flashers (VPX's image parts) are never bulbs.
struct GiBulb {
    std::vector<std::string> parts;
    wizard::Point position;
    bool effect = false;
};
struct GiGroup {
    // The collection's name as the table spells it; empty for the gi lights in none.
    std::string name;
    // The WPC GI number the script switches it with; nothing when it was not found.
    std::optional<int> wpc;
    std::vector<GiBulb> bulbs;
};
struct UnpackedTable {
    double left = 0;
    double top = 0;
    double right = 0;
    double bottom = 0;
    // The playfield picture as the table names it, and its file; empty when there is none.
    std::string imageName;
    std::filesystem::path image;
    // The parts on the playfield that can be a device (lights, flashers, switches' and coils'
    // parts, primitives, walls, rubbers), in name order.
    std::vector<TablePart> parts;
    // The devices found, by kind and number.
    std::vector<TableDevice> devices;
    // Lights on the playfield that no lamp or flasher was found for.
    std::vector<std::string> unassignedLights;
    // The inserts: the outlines of the lights that light the playfield picture from below (their
    // image is the playfield's, or they are on a layer or in a group called Inserts), as
    // playfield positions, for the playfield seen from below.
    std::vector<std::vector<wizard::Point>> inserts;
    // The holes a playfield picture's transparency does not show: its kickers (saucers, scoops,
    // poppers behind walls, the outhole and the trough), not an autoplunger. Their centre as a
    // playfield position, their radius a fraction of the playfield's width.
    struct Hole {
        wizard::Point centre;
        double radius = 0;
    };
    std::vector<Hole> holes;
    // The general illumination: its strings as the table groups its lights (GiStrings below).
    std::vector<GiGroup> gi;
};

// A GI LED of the game and the bulb of the table it takes the place of.
struct GiPlacement {
    std::string componentId;
    // The bulb's index in the list given.
    std::size_t bulb = 0;
    wizard::Point position;
    std::optional<wizard::Point> current;
};
// The game's GI LEDs of a string (number: ppuc's, the WPC GI number + 1) for a table's bulbs of
// it: an LED placed already takes the bulb nearest to it, the others the bulbs left in the
// table's order, by their place on their LED string. LEDs beyond the bulbs stay as they are.
[[nodiscard]] std::vector<GiPlacement> giPlacements(const model::Game& game, int number,
                                                    const std::vector<wizard::Point>& bulbs);

// Reads a table VPX unpacked into the folder. Nothing, with `error` set, when the folder has
// no table.json or the table has no playfield bounds.
[[nodiscard]] std::optional<UnpackedTable> readUnpackedTable(const std::filesystem::path& folder,
                                                             text::Message* error = nullptr);

// The parts' devices for a table whose parts and script are given, for readUnpackedTable() and
// the tests. `collections` maps a collection's name (lower case) to its parts' names.
struct ScriptedPart {
    TablePart part;
    // A light's timer interval, for vpmMapLights.
    int timerInterval = 0;
    // A light's reach (its radius), for telling a GI bulb from an effect.
    double radius = 0;
};
[[nodiscard]] std::vector<TableDevice>
findDevices(const std::vector<ScriptedPart>& parts, const std::string& script,
            const std::vector<std::pair<std::string, std::vector<std::string>>>& collections = {});

// The WPC GI number of each collection a script's Select Case names (lower-case names).
[[nodiscard]] std::vector<std::pair<std::string, int>>
giStringsOfScript(const std::string& script, const std::vector<std::string>& collections);
// The GI strings of a table whose parts, collections and script are given, for
// readUnpackedTable() and the tests. A part's `radius` is a light's reach.
[[nodiscard]] std::vector<GiGroup>
findGi(const std::vector<ScriptedPart>& parts, const std::string& script,
       const std::vector<std::pair<std::string, std::vector<std::string>>>& collections);


// A device of the game a device of the table places.
struct Placement {
    DeviceKind kind = DeviceKind::Lamp;
    int number = 0;
    std::string componentId;
    // Where it is now; nothing when it has no position yet.
    std::optional<wizard::Point> current;
    // Where the table has it.
    wizard::Point position;
    std::vector<std::string> parts;
    bool fromScript = false;
};

// The game's devices of a kind: switches and matrix switches; lamps (LEDs in the role lamp,
// matrix lamps, outputs of the type lamp); flashers (LEDs in the role flasher, outputs of the
// type flasher); coils (the other outputs). The kind of a component, or nothing.
[[nodiscard]] std::optional<DeviceKind> deviceKind(const model::Component& component);

// Every device of the game the table has, one placement per component (a lamp of two LEDs is
// two), in the game's order.
[[nodiscard]] std::vector<Placement> placements(const model::Game& game,
                                                const UnpackedTable& table);

// The table's devices the game has nothing of that kind and number for.
[[nodiscard]] std::vector<TableDevice> unmatched(const model::Game& game,
                                                 const UnpackedTable& table);

// A device of the table the game has nothing of that kind and number for, as the game would get
// it from From VPX Table (VpxTableImportDialog, "Create"): a switch (in the switch matrix when
// the game has one), a lamp (in the lamp matrix when the game has one, else an output of the type
// lamp), a flasher (an output of the type flasher), a coil (an output of the type coil, motor or
// shaker by its name). Its number and position are the table's; its board, port and pulse times
// are left for the user: validation says what each still needs ("is on no board", a coil's
// "nothing bounds this coil"), and no maximum pulse time is guessed for a coil.
struct NewDevice {
    TableDevice device;
    std::string description;
    model::ComponentKind component = model::ComponentKind::Switch;
    // An output's type.
    std::string type;
    // The matrix it goes into; empty for none.
    std::string parentId;
};
// The description a device of the table gets: its name with its prefix (Sol, sw, s, l, f, ...)
// and number left out and its words split ("SolTrough" -> "Trough", "LeftSlingshot" -> "Left
// Slingshot"); a coil without one by its part (a flipper, a jet bumper); else "Switch 15".
[[nodiscard]] std::string deviceDescription(const TableDevice& device);
[[nodiscard]] std::vector<NewDevice> newDevices(const model::Game& game, const UnpackedTable& table);
// One step that adds them; `ids` receives their IDs in the order given.
[[nodiscard]] edit::Command createDevices(const model::Game& game, const std::vector<NewDevice>& devices,
                                          std::vector<std::string>* ids = nullptr);

// The distance between two positions, in fractions of the playfield's width (its length
// weighted by the usual 1:2.2 of a playfield), for telling a moved device from a wrong match.
[[nodiscard]] double distance(wizard::Point a, wizard::Point b);

// Whether a path is a playfield picture: the machine's, a file of the game folder
// (runtime::kPlayfieldPicture), or a variant's own at the same place under its files
// (runtime::variantFilesPrefix()).
[[nodiscard]] bool isPlayfieldPicture(const std::string& path);
// The playfield seen from below for a playfield picture: the plywood with its holes and inserts,
// no art. Project media (project/media/underside/), never in a game folder: the machine's
// playfield's is underside/playfield.png, a variant's underside/<variant ID>.png. Empty for a
// picture that is not a playfield's.
inline constexpr const char* kUndersideFolder = "project/media/underside/";
[[nodiscard]] std::string undersidePicture(const std::string& playfieldPicture);

[[nodiscard]] const char* kindKey(DeviceKind kind);

} // namespace ppucconfig::vpx
