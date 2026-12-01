#include "model/BoardTypes.h"

namespace ppucconfig::model {

namespace {

// Pins labelled prefix1, prefix2, ... whose config-tool numbers start at firstConnector.
std::vector<BoardPin> numbered(const std::string& prefix, int firstConnector,
                               const std::vector<int>& gpios)
{
    std::vector<BoardPin> pins;
    for (std::size_t i = 0; i < gpios.size(); ++i) {
        const int index = static_cast<int>(i);
        pins.push_back({firstConnector + index, gpios[i], prefix + std::to_string(index + 1)});
    }
    return pins;
}

std::vector<BoardPin> joined(std::initializer_list<std::vector<BoardPin>> groups)
{
    std::vector<BoardPin> pins;
    for (const std::vector<BoardPin>& group : groups) {
        pins.insert(pins.end(), group.begin(), group.end());
    }
    return pins;
}

const std::vector<int> kInputs = {3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18};
// The WS2812 connector every board carries, config-tool's pin 25.
const std::vector<BoardPin> kLed = {{25, 29, "LED"}};

} // namespace

const std::vector<BoardType>& boardTypes()
{
    static const std::vector<BoardType> types = {
        {"IO_16_8_1",
         joined({numbered("In_", 1, kInputs),
                 numbered("Out_", 17, {19, 20, 21, 22, 23, 24, 26, 27}), kLed})},
        // The outputs run the other way round than on IO_16_8_1 (boards/IO_16x8_matrix.php).
        {"IO_16x8_matrix",
         joined({numbered("In_", 1, kInputs),
                 numbered("Out_", 17, {27, 26, 24, 23, 22, 21, 20, 19}), kLed})},
        {"Out_8x10",
         joined({numbered("Lo_", 1, {12, 11, 10, 9, 8, 7, 6, 5, 4, 3}),
                 numbered("Hi_", 11, {24, 23, 22, 21, 20, 19, 18, 17}), kLed})},
        {"Opto_16", joined({numbered("In_", 1, kInputs), kLed})},
    };
    return types;
}

const BoardType* boardType(std::string_view name)
{
    if (name.empty()) {
        name = "IO_16_8_1";
    }
    for (const BoardType& type : boardTypes()) {
        if (type.name == name) {
            return &type;
        }
    }
    return nullptr;
}

std::optional<int> gpioOfConnector(std::string_view boardTypeName, int connector)
{
    if (const BoardType* type = boardType(boardTypeName)) {
        for (const BoardPin& pin : type->pins) {
            if (pin.connector == connector) {
                return pin.gpio;
            }
        }
    }
    return std::nullopt;
}

std::string portLabel(std::string_view boardTypeName, int gpio)
{
    if (const BoardType* type = boardType(boardTypeName)) {
        for (const BoardPin& pin : type->pins) {
            if (pin.gpio == gpio) {
                return pin.label + " (GPIO " + std::to_string(gpio) + ")";
            }
        }
    }
    return "GPIO " + std::to_string(gpio);
}

} // namespace ppucconfig::model
