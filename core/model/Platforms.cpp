#include "model/Platforms.h"

#include <algorithm>
#include <optional>

#include "model/Lamps.h"
#include "model/Schema.h"

namespace ppucconfig::model {

namespace {

constexpr std::string_view kSequential = "(column - 1) x 8 + row, 1 to 64";
constexpr std::string_view kColumnRow = "column x 10 + row";

// Williams System 3 to 11 share their cabinet: the coin door's buttons below 0, the rest at the
// start of the matrix.
std::vector<CabinetSwitch> williamsCabinet()
{
    return {{-7, "Advance"},     {-6, "Up/Down"},       {-5, "CPU Diagnostic"},
            {-4, "Sound Diagnostic"}, {1, "Plumb Bob Tilt"}, {2, "Ball Roll Tilt"},
            {3, "Start"},        {4, "Right Coin"},     {5, "Center Coin"},
            {6, "Left Coin"},    {7, "Slam Tilt"},      {8, "High Score Reset"}};
}

// Nuova Bell built its games with Bally's MPU, and PinMAME runs them with Bally's driver.
std::vector<CabinetSwitch> ballyCabinet()
{
    return {{-7, "Self Test"}, {-6, "CPU Diagnostic"}, {-5, "Sound Diagnostic"}, {6, "Start"},
            {7, "Tilt"},       {9, "Coin 1"},          {10, "Coin 2"},           {11, "Coin 3"},
            {16, "Slam Tilt"}};
}

std::vector<Platform> makeList()
{
    std::vector<CabinetSwitch> system3 = williamsCabinet();
    system3.insert(system3.begin() + 4, {-3, "Master Command Enter"});
    return {
        {"WPC", "Williams/Bally WPC", {31}, 22, kColumnRow,
         {{1, "Left Coin"}, {2, "Center Coin"}, {3, "Right Coin"}, {4, "4th Coin"},
          {5, "Escape"}, {6, "Down"}, {7, "Up"}, {8, "Enter"}, {13, "Start"},
          {14, "Plumb Bob Tilt"}, {21, "Slam Tilt"}, {22, "Coin Door Closed"}},
         {112, 114, 116, 118}},
        {"DE", "Data East", {23}, 0, kSequential,
         {{-7, "Black"}, {-6, "Green"}, {1, "Tilt"}, {2, "Ball Roll Tilt"},
          {3, "Start"}, {4, "Coin 1"}, {5, "Coin 2"}, {6, "Coin 3"}, {7, "Slam Tilt"}},
         {82, 84, 86, 88}},
        {"SYS3", "Williams System 3", {23}, 0, kSequential, system3, {82, 84, 81, 83}},
        {"SYS4", "Williams System 4", {23}, 0, kSequential, system3, {82, 84, 81, 83}},
        {"SYS6", "Williams System 6", {23}, 0, kSequential, system3, {82, 84, 81, 83}},
        {"SYS7", "Williams System 7", {25}, 0, kSequential, williamsCabinet(), {82, 84, 83, 81}},
        {"SYS11", "Williams System 11", {23}, 0, kSequential, williamsCabinet(),
         {82, 84, 81, 83}},
        {"BALLY35", "Bally AS-2518", {19}, 0, kSequential, ballyCabinet(), {82, 84, 81, 83}},
        {"BALLY6803", "Bally 6803", {19}, 0, kSequential,
         // The keypad behind the coin door, without which nobody gets into the settings. The first
         // games (6803A in PinMAME) have none; its 1 to 3 share the coin switches.
         {{-7, "Self Test"}, {-6, "Sound Diagnostic"}, {6, "Start"}, {9, "Coin 3/Keypad 3"},
          {10, "Coin 1/Keypad 2"}, {11, "Coin 2/Keypad 1"}, {14, "Slam Tilt"}, {15, "Tilt"},
          {1, "Keypad Enter"}, {2, "Keypad 0"}, {3, "Keypad Clear"}, {4, "Keypad Game"},
          {12, "Keypad A"}, {17, "Keypad 6"}, {18, "Keypad 5"}, {19, "Keypad 4"},
          {20, "Keypad B"}, {25, "Keypad 9"}, {26, "Keypad 8"}, {27, "Keypad 7"},
          {28, "Keypad C"}},
         {82, 84, 81, 83}},
        {"STERN", "Stern MPU-100/200", {19}, 0, kSequential,
         // An MPU-100 (Pinball to Dracula) has its coins and slam tilt where a Bally has them
         // (PinMAME's by35.c); stern.vbs only knows the MPU-200's.
         {{-7, "Self Test"}, {-6, "CPU Diagnostic"}, {-5, "Sound Diagnostic"}, {6, "Start"},
          {7, "Tilt"}, {1, "Coin 1 (MPU-200)"}, {2, "Coin 2 (MPU-200)"},
          {3, "Coin 3 (MPU-200)"}, {8, "Slam Tilt (MPU-200)"}, {9, "Coin 1 (MPU-100)"},
          {10, "Coin 2 (MPU-100)"}, {11, "Coin 3 (MPU-100)"}, {16, "Slam Tilt (MPU-100)"}},
         {82, 84, 81, 83}},
        {"NUOVA", "Nuova Bell", {19}, 0, kSequential, ballyCabinet(), {82, 84, 81, 83}},
        {"HANKIN", "Hankin", {19}, 0, kSequential,
         // A Bally MPU with the rows the other way round. PinMAME's by35.c reads the CPU diagnostic
         // button at -6; Hankin.vbs has it at -4, where nothing reads it.
         {{-7, "Self Test"}, {-6, "CPU Diagnostic"}, {2, "Tilt"}, {3, "Start"},
          {9, "Slam Tilt"}, {16, "Coin 1"}},
         {82, 84, 81, 83}},
        {"GAMEPLAN", "Game Plan", {16}, 0, kSequential,
         {{-7, "Sound Diagnostic"}, {-6, "CPU Test"}, {1, "Accounting Reset"}, {2, "Start"},
          {3, "Slam Tilt"}, {5, "Coin 2"}, {6, "Coin 3"}, {7, "Coin 1"}, {8, "Tilt"},
          {26, "Self Test"}},
         {82, 84, 81, 83}},
        // Generation 1 has no game-on solenoid: its flippers are always live in PinMAME (atari.c).
        {"ATARI2", "Atari Generation 2", {16}, 0, "(column - 1) x 8 + row - 1, 0 to 63",
         {{0, "Self Test"}, {2, "Start"}, {3, "Left Coin"}, {4, "Right Coin"},
          {7, "CPU Diagnostic"}, {48, "Tilt"}},
         {81, 83}},
        {"ALVING", "Alvin G.", {27}, 0, kSequential,
         {{-7, "Test"}, {-6, "Enter"}, {-5, "Ticket"}, {1, "Coin 1"}, {2, "Coin 2"},
          {3, "Coin 3"}, {4, "Coin 4"}, {5, "Slam Tilt"}, {9, "Start"}, {10, "Tilt"},
          {15, "Volume Up"}, {16, "Volume Down"}},
         {114, 116, 115, 117}},
        // Bushido has its game-on at 5, the later games at 25 (spinb.c).
        {"SPINBALL", "Spinball", {25, 5}, 0, "the manual's switch number, 30 to 97",
         // Bushido has a trough switch at 31. 20 is spinball.vbs's -8, see GTS80.
         {{20, "Contact Test"}, {30, "Coin 1"}, {31, "Coin 2 (not Bushido)"}, {32, "Coin 3"},
          {33, "Tilt"}, {34, "Start"}, {35, "Reset"}, {36, "Economic Test"},
          {37, "Technical Test"}},
         {131, 133, 132, 134}},
        // No flipper buttons: PinMAME offers them above 1000 (TAITO_m2sw), out of the bus's reach, and
        // they reach no ROM. The Z80 Mr. Black (mrblkz80) has other numbers and is not meant here.
        {"TAITO", "Taito do Brasil", {18}, 0, "row x 10 + column - 1",
         {{0, "Coin 1"}, {7, "Diagnostics"}, {10, "Start"}, {17, "Statistics"}, {20, "Slam Tilt"},
          {27, "Adjustments"}, {30, "Tilt"}, {37, "Configurations"}, {40, "Test/Reset"},
          {47, "Enter"}, {50, "Coin Door"}, {57, "Sound Test"}, {60, "Box Door"}, {70, "Coin 2"}},
         {}},
        // 61 is Play1.vbs's 59, see GTS80.
        {"PLAYMATIC1", "Playmatic, first generation", {17}, 0, "(column - 1) x 10 + row",
         {{5, "Tilt"}, {7, "Start"}, {56, "Coin 3"}, {57, "Coin 2"}, {58, "Coin 1"},
          {61, "Self Test"}, {62, "Slam Tilt/Reset"}, {63, "Set Replay 1"}, {64, "Set Replay 2"},
          {65, "Set Replay 3"}},
         {102, 104, 103, 105}},
        // ppuc bridges the gaps PinMAME makes in the game-on of these two (its GameOnHold.h).
        {"PLAYMATIC2", "Playmatic, second generation", {8}, 0, "(column - 1) x 10 + row",
         {{1, "Coin 1"}, {2, "Coin 2"}, {3, "Coin 3"}, {4, "Start"}, {6, "Self Test"},
          {7, "Tilt"}, {8, "Reset"}},
         {102, 104, 103, 105}},
        {"PLAYMATIC4", "Playmatic, fourth generation", {1}, 0, "(column - 1) x 10 + row",
         {{-7, "Reset"}, {-4, "Diagnostics"}, {1, "Coin 1"}, {2, "Coin 2"}, {3, "Coin 3"},
          {4, "Tilt"}, {5, "Advance Step/Coin Door"}, {7, "Start"}, {8, "Advance Digit/Self Test"}},
         {102, 104, 103, 105}},
        // A Zaccaria has no game-on solenoid. ppuc makes 33 up (its MadeGameOn.h): generation 1 from
        // solenoid 26, on while no game runs, generation 2 from lamp 20.
        {"ZAC1", "Zaccaria, first generation", {33}, 0, "(column - 1) x 8 + row - 1, 0 to 63",
         {{-2, "Programming"}, {-1, "Sound Diagnostic"}, {0, "Diagnostics"}, {1, "Tilt"},
          {2, "Slam Tilt"}, {3, "Start"}, {4, "Coin 1"}, {5, "Coin 2"}, {6, "Coin 3"},
          {7, "Printer Log"}, {14, "High Score Adjust"}, {15, "Test Mode/High Score Reset"}},
         {81, 83, 82, 84}},
        {"ZAC2", "Zaccaria, second generation", {33}, 0, "(column - 1) x 8 + row - 1, 0 to 63",
         {{-1, "Sound Diagnostic"}, {0, "Advance Test"}, {1, "Return Test"}, {2, "Slam Tilt"},
          {3, "Service Credit"}, {4, "Coin 1"}, {5, "Coin 2"}, {6, "Coin 3"}, {9, "Start"},
          {10, "Tilt"}, {15, "Printer Log"}},
         {81, 83, 82, 84}},
        // The flipper buttons are 151 and 153 in inder_centaur.vbs, which INDERP_m2sw does not know.
        {"INDER1", "Inder, 1979 and 1980", {9}, 0, "(column + 2) x 10 + row - 1",
         {{50, "Coin 1"}, {51, "Coin 2"}, {52, "Coin 3"}, {53, "Start"}, {56, "Tilt"}},
         {131, 133}},
        // ppuc bridges the gaps PinMAME may make in the game-on (its GameOnHold.h).
        {"INDER2", "Inder, from 1985", {5}, 0, "(column + 4) x 10 + row - 1",
         {{50, "Coin 1"}, {51, "Coin 2"}, {53, "Tilt"}, {54, "Start"}, {55, "Reset"},
          {56, "Economic Adjusts"}, {57, "Self Test"}},
         {151, 153}},
        // peyper.vbs has the game-on 17 and the flipper buttons 81 and 83. PinMAME releases the
        // flippers with 30 and offers the buttons as 101 and 103 (peyper.c).
        {"PEYPER", "Peyper, Sonic, Video Dens", {30}, 0, "(column - 1) x 10 + row - 1, from 0",
         {{-6, "Reset"}, {-5, "Tilt"}, {-4, "Start"}, {-3, "Coin 1"}, {-2, "Coin 3"},
          {-1, "Coin 2"}},
         {101, 103}},
        // A MAC has a game while solenoids 9 and 15 are both on. ppuc makes 33 of them (its
        // MadeGameOn.h). mac.vbs has 10.
        {"MAC", "MAC", {33}, 0, kSequential,
         {{-1, "SW1"}, {0, "40V Line"}, {1, "Start"}, {2, "Coin 1"}, {3, "Coin 2"}, {4, "Tilt"},
          {5, "Slam Tilt"}, {6, "Coin 3"}, {7, "Reset RAM"}},
         {82, 84}},
        {"CICPLAY", "CICPlay", {9}, 0, kSequential,
         {{-1, "SW1"}, {0, "40V Line"}, {1, "Start"}, {2, "Coin 1"}, {3, "Coin 2"},
          {4, "Slam Tilt"}, {5, "Tilt"}},
         {82, 84}},
        // System 4 has no game-on: its ROM drives the flippers itself (ltd.c).
        {"LTD3", "LTD System III", {17}, 0, kSequential,
         {{-7, "Coin"}, {1, "Tilt"}, {30, "Start"}},
         {82, 84}},
        {"WHITESTAR", "Sega/Stern Whitestar", {15, 48}, 0, kSequential,
         {{0, "Black"}, {-1, "Green"}, {-2, "Red"}, {-3, "Memory Protect"}, {4, "Coin 3"},
          {5, "Coin 1"}, {6, "Coin 2"}, {54, "Start"}, {55, "Slam Tilt"}, {56, "Tilt"},
          // The two games of sega2.vbs, with solenoid 48.
          {1, "Tilt (Apollo 13, GoldenEye)"}, {3, "Start (Apollo 13, GoldenEye)"},
          {8, "Slam Tilt (Apollo 13, GoldenEye)"},
          {63, "Left Flipper Button (Apollo 13, GoldenEye)"},
          {64, "Right Flipper Button (Apollo 13, GoldenEye)"}},
         {82, 84, 81, 83}},
        {"SAM", "Stern SAM", {33}, 0, kSequential,
         {{0, "Select"}, {-1, "Plus"}, {-2, "Minus"}, {-3, "Back"}, {-4, "Dedicated 20"},
          {-5, "Ticket Notch"}, {-6, "Slam Tilt"}, {-7, "Tilt"}, {15, "Tournament"},
          {16, "Start"}, {65, "Coin 1"}, {66, "Coin 2"}, {67, "Coin 3"}},
         {82, 84, 86, 88}},
        {"SPIKE1", "Stern SPIKE 1", {33}, 116, "the manual's switch number, nothing converted",
         {{109, "Select"}, {110, "Plus"}, {111, "Minus"}, {112, "Back"},
          {116, "Coin Door Closed"}},
         {}},
        {"GTS1", "Gottlieb System 1", {17}, 0, "row x 10 + column - 1",
         {{0, "Play/Test"}, {1, "Coin 1"}, {2, "Coin 2"}, {3, "Start"}, {4, "Tilt"},
          {56, "Audit Reset"}, {76, "Slam Tilt"}},
         {82, 84, 81, 83}},
        {"GTS80", "Gottlieb System 80", {10}, 0, "row x 10 + column - 1",
         // The two beside the matrix are -1 and -4 in sys80.vbs. PinMAME offers them to ppuc by
         // the matrix's rule, as column 0 (GTS80_m2sw), and does not know -1 and -4 there.
         {{7, "Self Test"}, {17, "Coin 1"}, {27, "Coin 2"}, {37, "Coin 3"}, {39, "Sound Test"},
          {47, "Start"}, {57, "Tilt"}, {69, "Slam Tilt"}},
         {112, 114, 113, 115}},
        {"GTS3", "Gottlieb System 3", {32}, 0, "strobe x 10 + return, both from 0",
         // Strobe 0 differs between the alphanumeric games and those with a DMD (gts3.h).
         {{-8, "Diagnostic"}, {-7, "Tilt"}, {-6, "Slam Tilt"}, {-5, "Printer (DMD)"},
          {0, "Coin 1"}, {1, "Coin 2"}, {2, "Coin 3"}, {3, "Start (alphanumeric)/Coin 4 (DMD)"},
          {4, "Left Advance (alphanumeric)/Start (DMD)"},
          {5, "Right Advance (alphanumeric)/Tournament (DMD)"}, {6, "Coin Door (DMD)"}},
         {141, 143, 145, 147}},
        {"CAPCOM", "Capcom", {51}, 0, "column x 8 + row + 8, the cabinet beside it 1 to 8",
         {{1, "Coin 1"}, {2, "Coin 2"}, {3, "Coin 3"}, {4, "Coin 4"}, {7, "Start"},
          {8, "Coin Door/Diagnostic"}, {9, "Slam Tilt"}, {10, "Tilt"}, {11, "Buy-In"},
          // Without the switch board the ROM reads these three in the matrix (capcom.c).
          {29, "Slam Tilt (Breakshot)"}, {30, "Tilt (Breakshot)"}, {31, "Buy-In (Breakshot)"}},
         {82, 84, 81, 83}},
    };
}

} // namespace

const std::vector<Platform>& platformList()
{
    static const std::vector<Platform> list = makeList();
    return list;
}

const Platform* platformOf(std::string_view name)
{
    const std::vector<Platform>& list = platformList();
    const auto found = std::find_if(list.begin(), list.end(),
                                    [&](const Platform& known) { return known.name == name; });
    return found == list.end() ? nullptr : &*found;
}

void followPlatform(value::Value& gameFields, std::string_view before)
{
    const value::Value* name = fieldAt(gameFields, "ioBoards.platform");
    const Platform* now = platformOf(name && name->isScalar() ? name->text() : std::string());
    if (!now) {
        return;
    }
    const Platform* old = platformOf(before);
    const auto follow = [&](std::string_view path, int64_t oldNumber, int64_t newNumber) {
        const value::Value* field = fieldAt(gameFields, path);
        const int64_t current = field ? field->toInteger().value_or(0) : 0;
        if (current != newNumber && (current == 0 || (old && current == oldNumber))) {
            setFieldAt(gameFields, path, value::Value::integer(newNumber));
        }
    };
    const auto gameOn = [](const Platform* platform) {
        return platform && !platform->gameOnSolenoids.empty()
                   ? static_cast<int64_t>(platform->gameOnSolenoids.front())
                   : 0;
    };
    follow("ioBoards.gameOnSolenoid", gameOn(old), gameOn(now));
    // Only taken back: a door switch the machine may not have is not declared for it.
    if (now->coinDoorClosedSwitch == 0 && old && old->coinDoorClosedSwitch != 0) {
        follow("ioBoards.coinDoorClosedSwitch", old->coinDoorClosedSwitch, 0);
    }
}

int64_t runtimeNumber(const Component& component)
{
    if (component.kind == ComponentKind::Led) {
        return firstLamp(component.fields, -1);
    }
    const value::Value* field = component.fields.find("number");
    const std::optional<int64_t> number = field ? field->toInteger() : std::nullopt;
    if (!number) {
        return -1;
    }
    const bool isSwitch = component.kind == ComponentKind::Switch ||
                          component.kind == ComponentKind::MatrixSwitch;
    return isSwitch ? busSwitchNumber(*number) : *number;
}

} // namespace ppucconfig::model
