#include "model/BoardTypes.h"

#include <algorithm>

namespace ppucconfig::model {

namespace {

// Pins labelled prefix1, prefix2, ... whose config-tool numbers start at firstConnector.
std::vector<BoardPin> numbered(const std::string& prefix, int firstConnector,
                               const std::vector<int>& gpios, PinRole role)
{
    std::vector<BoardPin> pins;
    for (std::size_t i = 0; i < gpios.size(); ++i) {
        const int index = static_cast<int>(i);
        pins.push_back(
            {firstConnector + index, gpios[i], prefix + std::to_string(index + 1), role});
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
const std::vector<BoardPin> kLed = {{25, 29, "LED", PinRole::Led}};

} // namespace

const std::vector<BoardType>& boardTypes()
{
    static const std::vector<BoardType> types = {
        {"IO_16_8_1",
         joined({numbered("In_", 1, kInputs, PinRole::Input),
                 numbered("Out_", 17, {19, 20, 21, 22, 23, 24, 26, 27}, PinRole::Output),
                 kLed}),
         MatrixCapacity{4, 4, 8, {4, 8}}, std::nullopt, true},
        // The outputs run the other way round than on IO_16_8_1 (boards/IO_16x8_matrix.php).
        {"IO_16x8_matrix",
         joined({numbered("In_", 1, kInputs, PinRole::Input),
                 numbered("Out_", 17, {27, 26, 24, 23, 22, 21, 20, 19}, PinRole::Output),
                 kLed}),
         MatrixCapacity{8, 1, 16, {}}, std::nullopt, false},
        {"Out_8x10",
         joined({numbered("Lo_", 1, {12, 11, 10, 9, 8, 7, 6, 5, 4, 3}, PinRole::Lamp),
                 numbered("Hi_", 11, {24, 23, 22, 21, 20, 19, 18, 17}, PinRole::Lamp), kLed}),
         std::nullopt, MatrixCapacity{8, 1, 10, {}}, false},
        {"Opto_16", joined({numbered("In_", 1, kInputs, PinRole::Input), kLed}), std::nullopt,
         std::nullopt, false},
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

namespace {

bool pinAllows(const BoardType& type, const BoardPin& pin, DeviceUse use)
{
    switch (use) {
    case DeviceUse::Switch:
        return pin.role == PinRole::Input;
    case DeviceUse::LedString:
        return pin.role == PinRole::Led;
    case DeviceUse::Lamp:
        // A lamp board drives lamps only; elsewhere a lamp is an output like any other.
        if (pin.role == PinRole::Lamp) {
            return true;
        }
        [[fallthrough]];
    case DeviceUse::Output:
        return pin.role == PinRole::Output ||
               (pin.role == PinRole::Input && type.inputsAreOutputs);
    }
    return false;
}

std::string useName(DeviceUse use)
{
    switch (use) {
    case DeviceUse::Switch:
        return "a switch input";
    case DeviceUse::Output:
        return "an output";
    case DeviceUse::Lamp:
        return "a lamp output";
    case DeviceUse::LedString:
        return "the LED connector";
    }
    return {};
}

} // namespace

std::string pinRefusal(std::string_view boardTypeName, DeviceUse use, int gpio)
{
    const BoardType* type = boardType(boardTypeName);
    if (!type) {
        return {};
    }
    for (const BoardPin& pin : type->pins) {
        if (pin.gpio != gpio) {
            continue;
        }
        if (pinAllows(*type, pin, use)) {
            return {};
        }
        if (use == DeviceUse::Output &&
            std::all_of(type->pins.begin(), type->pins.end(), [](const BoardPin& p) {
                return p.role == PinRole::Lamp || p.role == PinRole::Led;
            })) {
            return type->name + " drives lamps only";
        }
        return pin.label + " (GPIO " + std::to_string(gpio) + ") is not " + useName(use) +
               " on " + type->name;
    }
    return "GPIO " + std::to_string(gpio) + " is no connector of " + type->name;
}

std::vector<int> usablePins(std::string_view boardTypeName, DeviceUse use)
{
    std::vector<int> gpios;
    if (const BoardType* type = boardType(boardTypeName)) {
        for (const BoardPin& pin : type->pins) {
            if (pinAllows(*type, pin, use)) {
                gpios.push_back(pin.gpio);
            }
        }
    }
    return gpios;
}

std::string matrixRefusal(std::string_view boardTypeName, bool lampMatrix, int rows)
{
    const BoardType* type = boardType(boardTypeName);
    if (!type) {
        return {};
    }
    const std::optional<MatrixCapacity>& capacity =
        lampMatrix ? type->lampMatrix : type->switchMatrix;
    const char* kind = lampMatrix ? "lamp" : "switch";
    if (!capacity) {
        std::string boards;
        for (const BoardType& other : boardTypes()) {
            if (lampMatrix ? other.lampMatrix.has_value() : other.switchMatrix.has_value()) {
                boards += (boards.empty() ? "" : " or ") + other.name;
            }
        }
        return type->name + " cannot run a " + kind + " matrix; put it on " + boards;
    }
    const bool allowed =
        capacity->rows.empty()
            ? rows >= capacity->minRows && rows <= capacity->maxRows
            : std::find(capacity->rows.begin(), capacity->rows.end(), rows) != capacity->rows.end();
    if (!allowed) {
        std::string counts;
        if (capacity->rows.empty()) {
            counts = std::to_string(capacity->minRows) + " to " + std::to_string(capacity->maxRows);
        } else {
            for (const int count : capacity->rows) {
                counts += (counts.empty() ? "" : " or ") + std::to_string(count);
            }
        }
        return std::string("a ") + kind + " matrix on " + type->name + " has " + counts + " rows";
    }
    return {};
}

int matrixPositions(std::string_view boardTypeName, bool lampMatrix, int rows)
{
    const BoardType* type = boardType(boardTypeName);
    if (!type || !matrixRefusal(boardTypeName, lampMatrix, rows).empty()) {
        return 0;
    }
    return (lampMatrix ? type->lampMatrix : type->switchMatrix)->columns * rows;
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
