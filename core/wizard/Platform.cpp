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
};

const std::map<std::string, PlatformTable, std::less<>>& platformTables()
{
    static const std::map<std::string, PlatformTable, std::less<>> tables = {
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
          {{29, 45}, {30, 46}, {31, 47}, {32, 48}}}},
    };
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

} // namespace ppucconfig::wizard
