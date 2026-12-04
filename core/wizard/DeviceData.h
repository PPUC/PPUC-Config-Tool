#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "wizard/PlayfieldDiagram.h"

namespace ppucconfig::wizard {

// The wizard's input: a transcription of a manual's switch matrix, lamp matrix and solenoid
// table as JSON (the format extractionPrompt() describes), read into a checked device list, as
// config-tool's DeviceDataParser.php.
//
// This is the last point at which a bad transcription can be refused for free: after it, a game
// of some 150 components is built from whatever it returned. So it is strict. Unknown keys are
// rejected (a misspelled key would otherwise vanish with what it meant to set), duplicate numbers
// are rejected, and so is a direct switch or flipper whose number the platform does not define.
// Every message names the entry it is about.

inline constexpr const char* kLocationPlayfield = "playfield";
inline constexpr const char* kLocationCabinet = "cabinet";
inline constexpr const char* kLocationBackbox = "backbox";

struct GameInfo {
    std::string title;
    std::string platform;
    // The ROM's name (dh_lx2); may be empty.
    std::string rom;
};

struct SwitchEntry {
    int number = 0;
    std::string description;
    bool opto = false;
    bool direct = false;
    bool button = false;
    // playfield, cabinet or backbox; a direct switch defaults to cabinet.
    std::string location = kLocationPlayfield;
    std::optional<Point> position;
};

struct CoilEntry {
    int number = 0;
    std::string description;
    // highPower, lowPower or genPurpose: the solenoid table's type column.
    std::string coilClass;
    // coil, lamp, motor or shaker.
    std::string type = "coil";
    std::string location = kLocationPlayfield;
    std::optional<int> fastFlipSwitch;
    // Switches that stop it on the board (a motor's end positions).
    std::vector<int> endSwitches;
    // The hold half of a pair driven as two outputs (a trap door's "High" and "Hold").
    bool holdWinding = false;
    // One winding the ROM holds energised for a while: a diverter, a gate, a lock-up pin.
    bool held = false;
    // A motor's voltage, when the manual gives it; sets its power on the coil rail.
    std::optional<int> voltage;
    std::optional<Point> position;
};

struct FlipperEntry {
    std::string name;
    // The driver channel: lowerRight, lowerLeft, upperRight or upperLeft, from the power
    // winding's number. Not where the flipper sits; its name says that.
    std::string position;
    // The platform's switches for the position, which the tool creates itself.
    int buttonSwitch = 0;
    int eosSwitch = 0;
    // The numbers PinMAME drives, already moved from the manual's (WPC 29-32 to 45-48).
    int powerCoil = 0;
    int holdCoil = 0;
};

// How many LEDs a flasher gets when the input does not say: a flasher dome or insert takes 3
// to 5 of them on the existing games, and 3 is the cautious end. Adjust it on the machine.
inline constexpr int kFlasherLeds = 3;
inline constexpr int kMaxFlasherLeds = 16;

// A flasher, lamp or GI string: an LED here, never a PWM output.
struct LedEntry {
    // PinMAME's number: an auxiliary driver board's flasher is already moved from the manual's.
    int number = 0;
    std::string description;
    std::string location = kLocationPlayfield;
    std::optional<Point> position;
    // How many LEDs of the string it lights, all keyed by its number. 1 for a lamp or GI.
    int leds = 1;
};

struct DeviceData {
    GameInfo game;
    std::vector<SwitchEntry> switches;
    std::vector<CoilEntry> coils;
    std::vector<FlipperEntry> flippers;
    std::vector<LedEntry> flashers;
    std::vector<LedEntry> lamps;
    std::vector<LedEntry> gi;
    // Where the playfield is on each location page, by DiagramKind::key (switches, lamps, coils).
    std::map<std::string, Corners> diagrams;
    // Entries left out on purpose ("switches[3] ("Always Closed"), which ppuc-pinmame does not
    // use"), for the preview to report.
    std::vector<std::string> skipped;
    // The same as messages, for the window to translate.
    std::vector<text::Message> skippedTexts;
};

struct ParseResult {
    // Set only when there are no errors; a partial result is never handed out.
    std::optional<DeviceData> data;
    std::vector<std::string> errors;
    // The same as messages, for the window to translate.
    std::vector<text::Message> errorTexts;
};

// Reads the wizard's JSON. All errors at once, each naming its entry ("coils[3] ("Knocker") has
// solenoid type ..."), since someone correcting a long document needs to be told where.
[[nodiscard]] ParseResult parseDeviceData(const std::string& json);

} // namespace ppucconfig::wizard
