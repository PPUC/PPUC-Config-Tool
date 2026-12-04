#pragma once

#include <optional>
#include <string>
#include <vector>

#include "wizard/DeviceData.h"

namespace ppucconfig::wizard {

// Which board and pin every device gets, as config-tool's HardwareAllocator.php. Three things are
// not negotiable, everything else is packing:
//
// 1. A coil with a fast-flip or stop switch shares a board with it: the board reacts locally
//    only when it owns both. Flipper buttons sit on a playfield board for exactly that reason.
// 2. Cabinet (and backbox) devices go on cabinet boards, playfield devices on playfield boards.
// 3. One LED string per board, on its LED connector.
//
// Nothing here touches a game: it turns a device list into a plan, which is what the preview
// shows before anything is created. Pins are config-tool's connector numbers (1-16 inputs, 17-24
// outputs, 25 the LED connector), from model/BoardTypes.h.

enum class Group { Playfield, Cabinet };

struct PlannedBoard {
    // 1, 2, ...: the board's number in the game.
    int index = 0;
    Group group = Group::Playfield;
    // IO_16_8_1 or Opto_16.
    std::string type;
    // "Playfield 1 (IO_16_8_1)".
    std::string description;
};

enum class SwitchRole { Switch, FlipperButton, FlipperEos };

struct PlannedSwitch {
    SwitchEntry entry;
    SwitchRole role = SwitchRole::Switch;
    // The flipper's name, for its button and end-of-stroke switch.
    std::string flipper;
    int board = 0;
    // The connector pin; 0 when the board had none left (said in the notes).
    int pin = 0;
};

enum class CoilRole { Coil, HoldWinding, FlipperPower, FlipperHold };

struct PlannedCoil {
    CoilEntry entry;
    CoilRole role = CoilRole::Coil;
    std::string flipper;
    int power = 0;
    int maxPulseTime = 0;
    int minPulseTime = 0;
    // A held coil: full power for holdPowerActivationTime, then holdPower.
    int holdPower = 0;
    int holdPowerActivationTime = 0;
    bool holdWinding = false;
    bool ignoreGameOn = false;
    // Switches that cut the output on the board: a motor's end positions, a flipper power
    // winding's end-of-stroke switch.
    std::vector<int> stopSwitches;
    int board = 0;
    int pin = 0;
};

enum class LedRole { Lamp, Flasher, Gi };

struct PlannedLed {
    int number = 0;
    std::string description;
    LedRole role = LedRole::Lamp;
    // Its place in the string, from 0.
    int stringPosition = 0;
    // Where it is on the playfield, as the input had it.
    std::optional<Point> playfield;
};

struct PlannedString {
    // Lamps, Flashers, GI or Cabinet.
    std::string label;
    int board = 0;
    int pin = 0;
    // Ordered along a path through the positions rather than as listed.
    bool orderedByPosition = false;
    std::vector<PlannedLed> leds;
};

struct Plan {
    std::vector<PlannedBoard> boards;
    // In the order they were placed.
    std::vector<PlannedSwitch> switches;
    std::vector<PlannedCoil> coils;
    std::vector<PlannedString> strings;
    // What is worth knowing about the allocation, in English.
    std::vector<std::string> notes;
    // The same as messages, for the window to translate.
    std::vector<text::Message> noteTexts;

    void note(text::Message message) { text::add(notes, noteTexts, std::move(message)); }
};

[[nodiscard]] Plan allocateHardware(const DeviceData& devices);

} // namespace ppucconfig::wizard
