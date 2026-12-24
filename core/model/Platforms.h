#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "model/Game.h"

namespace ppucconfig::model {

// What PinMAME fixes for every machine of a platform, as the VPX scripts name it (sam.vbs,
// s6.vbs, WPC.vbs ...): the numbers a manual does not print, and how it numbers the ones it does.

struct CabinetSwitch {
    int number;
    std::string_view name;
};

struct Platform {
    // ioBoards.platform, as libppuc reads it (its Platforms.h).
    std::string_view name;
    std::string_view machines;
    // The solenoid that is on while a game runs, the usual one first: Whitestar has two.
    // Empty: PinMAME has none for the platform.
    std::vector<int> gameOnSolenoids;
    // The coin door's closed switch, 0 when the ROM reads none.
    int coinDoorClosedSwitch;
    // How the numbers of the switch matrix are made of column and row.
    std::string_view matrixRule;
    // Beside the matrix or fixed in it: coin door buttons, coins, start, tilt.
    std::vector<CabinetSwitch> cabinet;
    // The flipper buttons: lower right, lower left, upper right, upper left.
    std::vector<int> flipperButtons;
};

[[nodiscard]] const std::vector<Platform>& platformList();
// Nothing for a name the tool does not know.
[[nodiscard]] const Platform* platformOf(std::string_view name);

// PinMAME numbers a machine's cabinet switches 0 and below. The bus knows 0 to 255, so they are
// written as 240 (PinMAME's 0), 241 (-1) ... 255 (-15); libppuc and ppuc do the same sum
// (SwitchNumbers.h). A project may hold either.
inline constexpr int64_t kLowestSwitchNumber = -15;
[[nodiscard]] constexpr int64_t busSwitchNumber(int64_t number)
{
    return number <= 0 && number >= kLowestSwitchNumber ? 240 - number : number;
}

// The number a switch or matrix switch has in the game folder, on the bus and in the rules; the
// number as it is for every other component, -1 without one.
// An LED that mixes three lamps goes by its first (model/Lamps.h).
[[nodiscard]] int64_t runtimeNumber(const Component& component);

// After the machine's platform changed from `before`: its game-on solenoid and coin door switch
// become the new platform's, unless the author had set numbers of their own.
void followPlatform(value::Value& gameFields, std::string_view before);

} // namespace ppucconfig::model
