#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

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
    // The holes a playfield picture's transparency does not show: the kickers on the playfield
    // itself (not on a ramp or a wall), but the trough's (drain, ball release), which VPX keeps
    // where there is no hole. Their centre as a playfield position, their radius a fraction of
    // the playfield's width.
    struct Hole {
        wizard::Point centre;
        double radius = 0;
    };
    std::vector<Hole> holes;
};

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
};
[[nodiscard]] std::vector<TableDevice>
findDevices(const std::vector<ScriptedPart>& parts, const std::string& script,
            const std::vector<std::pair<std::string, std::vector<std::string>>>& collections = {});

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
