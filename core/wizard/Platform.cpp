#include "wizard/Platform.h"

#include <algorithm>
#include <utility>

namespace ppucconfig::wizard {

namespace {

struct PlatformTable {
    std::map<int, std::string> direct;
    // Flipper position to button and end-of-stroke switch, in the order the positions are
    // offered.
    std::vector<std::pair<std::string, std::pair<int, int>>> flippers;
    std::map<int, int> flipperCoils;
    // The manual's power winding of each flipper channel, to the channel.
    std::map<int, std::string> flipperChannelByPowerCoil;
    MachineNumbers machine;
    // The auxiliary driver board's outputs, the manual's number to PinMAME's.
    std::map<int, int> auxDrivers;
};

const std::map<std::string, PlatformTable, std::less<>>& platformTables()
{
    static const std::map<std::string, PlatformTable, std::less<>> tables = [] {
        std::map<std::string, PlatformTable, std::less<>> known = {
        {"WPC",
         {// The D column: dedicated grounded switches, read outside the matrix.
          {{1, "Left Coin Chute"},
           {2, "Center Coin Chute"},
           {3, "Right Coin Chute"},
           {4, "4th Coin Chute"},
           {5, "Service Credit/Escape"},
           {6, "Volume Down"},
           {7, "Volume Up"},
           {8, "Begin Test"}},
          // Fliptronic: buttons swLRFlip 112, swLLFlip 114, swURFlip 116, swULFlip 118; end of
          // stroke swLREOS 111, swLLEOS 113, swUREOS 115, swULEOS 117.
          {{"lowerRight", {112, 111}},
           {"lowerLeft", {114, 113}},
           {"upperRight", {116, 115}},
           {"upperLeft", {118, 117}}},
          // PinMAME uses 29-31 itself (state bits, game on), so the lower flippers move to 45-48.
          {{29, 45}, {30, 46}, {31, 47}, {32, 48}},
          // Fliptronic II: 29/30 lower right, 31/32 lower left, 33/34 upper right, 35/36 upper
          // left, power winding first. The channel is the driver's, not where the flipper sits.
          {{29, "lowerRight"}, {31, "lowerLeft"}, {33, "upperRight"}, {35, "upperLeft"}},
          // PinMAME's game-on solenoid, and the coin door's switch in the matrix.
          {31, 22},
          // The 8-driver board, C37-C44: PinMAME's wpc.c writes it to its custom solenoids,
          // which start at 51 (CORE_FIRSTCUSTSOL).
          {{37, 51}, {38, 52}, {39, 53}, {40, 54}, {41, 55}, {42, 56}, {43, 57}, {44, 58}}}},
    };
        // WPC-95 (Congo, Attack from Mars ...) is WPC with four outputs of its own on the driver
        // board, C37-C40 (LED boards, strobes), and no 8-driver board. PinMAME has them as 37-40
        // and again as 41-44, where the VPX tables look (core.c).
        PlatformTable wpc95 = known.at("WPC");
        wpc95.auxDrivers = {{37, 41}, {38, 42}, {39, 43}, {40, 44}};
        known.emplace(kWpc95, std::move(wpc95));
        return known;
    }();
    return tables;
}

const PlatformTable* tableOf(std::string_view platform)
{
    const auto found = platformTables().find(platform);
    return found == platformTables().end() ? nullptr : &found->second;
}

std::optional<std::pair<int, int>> flipperSwitches(std::string_view platform,
                                                   std::string_view position)
{
    if (const PlatformTable* table = tableOf(platform)) {
        for (const auto& [name, numbers] : table->flippers) {
            if (name == position) {
                return numbers;
            }
        }
    }
    return std::nullopt;
}

} // namespace

std::string_view projectPlatform(std::string_view platform)
{
    return platform == kWpc95 ? std::string_view("WPC") : platform;
}

bool isKnownPlatform(std::string_view platform)
{
    const PlatformTable* table = tableOf(platform);
    return table && (!table->direct.empty() || !table->flippers.empty());
}

const std::map<int, std::string>& directSwitches(std::string_view platform)
{
    static const std::map<int, std::string> none;
    const PlatformTable* table = tableOf(platform);
    return table ? table->direct : none;
}

std::vector<std::string> flipperPositions(std::string_view platform)
{
    std::vector<std::string> positions;
    if (const PlatformTable* table = tableOf(platform)) {
        for (const auto& flipper : table->flippers) {
            positions.push_back(flipper.first);
        }
    }
    return positions;
}

std::optional<int> flipperButtonNumber(std::string_view platform, std::string_view position)
{
    const auto numbers = flipperSwitches(platform, position);
    return numbers ? std::optional<int>(numbers->first) : std::nullopt;
}

std::optional<int> flipperEosNumber(std::string_view platform, std::string_view position)
{
    const auto numbers = flipperSwitches(platform, position);
    return numbers ? std::optional<int>(numbers->second) : std::nullopt;
}

std::optional<std::string> flipperChannelOf(std::string_view platform, int manualPowerCoil)
{
    if (const PlatformTable* table = tableOf(platform)) {
        const auto found = table->flipperChannelByPowerCoil.find(manualPowerCoil);
        if (found != table->flipperChannelByPowerCoil.end()) {
            return found->second;
        }
    }
    return std::nullopt;
}

MachineNumbers machineNumbers(std::string_view platform)
{
    const PlatformTable* table = tableOf(platform);
    return table ? table->machine : MachineNumbers{};
}

int flipperCoilNumber(std::string_view platform, int manualNumber)
{
    if (const PlatformTable* table = tableOf(platform)) {
        const auto found = table->flipperCoils.find(manualNumber);
        if (found != table->flipperCoils.end()) {
            return found->second;
        }
    }
    return manualNumber;
}

int auxDriverNumber(std::string_view platform, int manualNumber)
{
    if (const PlatformTable* table = tableOf(platform)) {
        const auto found = table->auxDrivers.find(manualNumber);
        if (found != table->auxDrivers.end()) {
            return found->second;
        }
    }
    return manualNumber;
}

const std::vector<std::string>& coilClasses()
{
    static const std::vector<std::string> classes = {kClassHighPower, kClassLowPower,
                                                     kClassGeneralPurpose};
    return classes;
}

bool isKnownCoilClass(std::string_view coilClass)
{
    const std::vector<std::string>& classes = coilClasses();
    return std::find(classes.begin(), classes.end(), coilClass) != classes.end();
}

const std::vector<std::string>& coilTypes()
{
    // The output types of config-tool's pwm_device vocabulary, flasher left out on purpose.
    static const std::vector<std::string> types = {"coil", "lamp", "motor", "shaker"};
    return types;
}

int powerFor(std::string_view coilClass, std::string_view type)
{
    // Every class runs at full power today (see kCoilPower); the class is still required, so
    // that a class with a lower power can be added here without the input changing.
    (void)coilClass;
    return type == "motor" ? kMotorPower : kCoilPower;
}

int motorPowerFor(int volts)
{
    return std::clamp((volts * 255 + kCoilRailVolts / 2) / kCoilRailVolts, 1, 255);
}

} // namespace ppucconfig::wizard
