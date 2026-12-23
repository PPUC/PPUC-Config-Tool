#include "model/BoardTypes.h"

#include <algorithm>

namespace ppucconfig::model {

namespace {

// Pins whose config-tool numbers start at firstConnector, on these GPIOs.
std::vector<BoardPin> numbered(int firstConnector, const std::vector<int>& gpios, PinRole role)
{
    std::vector<BoardPin> pins;
    for (std::size_t i = 0; i < gpios.size(); ++i) {
        pins.push_back({firstConnector + static_cast<int>(i), gpios[i], role});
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
const std::vector<BoardPin> kLed = {{25, 29, PinRole::Led}};

} // namespace

const std::vector<BoardType>& boardTypes()
{
    static const std::vector<BoardType> types = {
        {"IO_16_8_1",
         joined({numbered(1, kInputs, PinRole::Input),
                 numbered(17, {19, 20, 21, 22, 23, 24, 26, 27}, PinRole::Output),
                 kLed}),
         MatrixCapacity{4, 4, 8, {4, 8}}, std::nullopt, true},
        // The outputs run the other way round than on IO_16_8_1 (boards/IO_16x8_matrix.php).
        {"IO_16x8_matrix",
         joined({numbered(1, kInputs, PinRole::Input),
                 numbered(17, {27, 26, 24, 23, 22, 21, 20, 19}, PinRole::Output),
                 kLed}),
         MatrixCapacity{8, 1, 16, {}}, std::nullopt, false},
        {"Out_8x10",
         joined({numbered(1, {12, 11, 10, 9, 8, 7, 6, 5, 4, 3}, PinRole::Lamp),
                 numbered(11, {24, 23, 22, 21, 20, 19, 18, 17}, PinRole::Lamp), kLed}),
         std::nullopt, MatrixCapacity{8, 1, 10, {}}, false},
        {"Opto_16", joined({numbered(1, kInputs, PinRole::Input), kLed}), std::nullopt,
         std::nullopt, false},
    };
    return types;
}

const BoardType* boardType(std::string_view name)
{
    if (name.empty()) {
        name = "IO_16_8_1";
    }
    if (name == kCpuTypeName) {
        static const BoardType cpu = {std::string(kCpuTypeName),
                                      numbered(1, {21, 22, 23, 24}, PinRole::Led), std::nullopt,
                                      std::nullopt, false};
        return &cpu;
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

// Why the pin is not one for the use, whole sentences so that a translation can order them.
text::Message wrongPin(DeviceUse use, int connector, const std::string& type)
{
    const char* pattern = "";
    switch (use) {
    case DeviceUse::Switch:
        pattern = QT_TRANSLATE_NOOP("ppucconfig::core", "connector %1 is not a switch input on %2");
        break;
    case DeviceUse::Output:
        pattern = QT_TRANSLATE_NOOP("ppucconfig::core", "connector %1 is not an output on %2");
        break;
    case DeviceUse::Lamp:
        pattern = QT_TRANSLATE_NOOP("ppucconfig::core", "connector %1 is not a lamp output on %2");
        break;
    case DeviceUse::LedString:
        pattern = QT_TRANSLATE_NOOP("ppucconfig::core",
                                    "connector %1 is not the LED connector on %2");
        break;
    }
    return text::message(pattern, connector, type);
}

} // namespace

text::Message pinRefusal(std::string_view boardTypeName, DeviceUse use, int gpio)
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
            return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 drives lamps only"),
                                 type->name);
        }
        return wrongPin(use, pin.connector, type->name);
    }
    return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "GPIO %1 is no connector of %2"),
                         gpio, type->name);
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

text::Message matrixRefusal(std::string_view boardTypeName, bool lampMatrix, int rows)
{
    const BoardType* type = boardType(boardTypeName);
    if (!type) {
        return {};
    }
    const std::optional<MatrixCapacity>& capacity =
        lampMatrix ? type->lampMatrix : type->switchMatrix;
    if (!capacity) {
        std::vector<text::Message> boards;
        for (const BoardType& other : boardTypes()) {
            if (lampMatrix ? other.lampMatrix.has_value() : other.switchMatrix.has_value()) {
                boards.push_back(text::literal(other.name));
            }
        }
        return text::message(
            lampMatrix
                ? QT_TRANSLATE_NOOP("ppucconfig::core", "%1 cannot run a lamp matrix; put it on %2")
                : QT_TRANSLATE_NOOP("ppucconfig::core",
                                    "%1 cannot run a switch matrix; put it on %2"),
            type->name, text::orList(boards));
    }
    const bool allowed =
        capacity->rows.empty()
            ? rows >= capacity->minRows && rows <= capacity->maxRows
            : std::find(capacity->rows.begin(), capacity->rows.end(), rows) != capacity->rows.end();
    if (!allowed) {
        text::Message counts;
        if (capacity->rows.empty()) {
            counts = text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 to %2"),
                                   capacity->minRows, capacity->maxRows);
        } else {
            std::vector<text::Message> numbers;
            for (const int count : capacity->rows) {
                numbers.push_back(text::literal(std::to_string(count)));
            }
            counts = text::orList(numbers);
        }
        return text::message(
            lampMatrix ? QT_TRANSLATE_NOOP("ppucconfig::core", "a lamp matrix on %1 has %2 rows")
                       : QT_TRANSLATE_NOOP("ppucconfig::core", "a switch matrix on %1 has %2 rows"),
            type->name, std::move(counts));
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
                return std::to_string(pin.connector);
            }
        }
    }
    return "GPIO " + std::to_string(gpio);
}

int highestAddress(std::string_view boardTypeName)
{
    const BoardType* type = boardType(boardTypeName);
    const int bits = type ? type->addressBits : BoardType{}.addressBits;
    return (1 << bits) - 1;
}

std::vector<AddressSwitch> addressSwitches(std::string_view boardTypeName, int64_t number)
{
    if (!addressRefusal(boardTypeName, number).empty()) {
        return {};
    }
    const BoardType* type = boardType(boardTypeName);
    const int bits = type ? type->addressBits : BoardType{}.addressBits;
    std::vector<AddressSwitch> switches;
    for (int position = 0; position < kAddressSwitchCount; ++position) {
        switches.push_back({position + 1, ((number >> position) & 1) != 0, position < bits});
    }
    return switches;
}

text::Message addressRefusal(std::string_view boardTypeName, int64_t number)
{
    const int highest = highestAddress(boardTypeName);
    if (number >= 0 && number <= highest) {
        return {};
    }
    const BoardType* type = boardType(boardTypeName);
    const std::string name = type ? type->name : std::string(boardTypeName);
    if (number > highest && number < (int64_t{1} << kAddressSwitchCount)) {
        // The switch has the positions, but the firmware does not read the high ones.
        return text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core",
                              "board number %1 cannot be set on the address switch of %2: the "
                              "board does not read switch 4 and would answer as number %3; use "
                              "0 to %4"),
            number, name, number & highest, highest);
    }
    return text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                           "board number %1 cannot be set on the address switch "
                                           "of %2; use 0 to %3"),
                         number, name, highest);
}

} // namespace ppucconfig::model
