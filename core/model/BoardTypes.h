#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ppucconfig::model {

// A connector pin of a board type and the RP2040 GPIO behind it. The runtime files name a
// device's GPIO ("port"); people wire by the label printed on the board.
struct BoardPin {
    // config-tool's pin number: the connector position its forms and content count by.
    int connector = 0;
    int gpio = 0;
    std::string label;
};

// The board types and their pins, from config-tool's boards/*.php (traced from the KiCad
// schematics there). What a pin may be used for is io-boards' to say
// (io-boards/src/PPUCBoardTypes.h, checked by libppuc-check), not this table's.
struct BoardType {
    std::string name;
    std::vector<BoardPin> pins;
};

[[nodiscard]] const std::vector<BoardType>& boardTypes();
// The type of the name; IO_16_8_1 for an empty name, as libppuc judges a board without a type.
[[nodiscard]] const BoardType* boardType(std::string_view name);
// The GPIO of config-tool's pin number on a board type; nothing for a pin the type does not have.
[[nodiscard]] std::optional<int> gpioOfConnector(std::string_view boardTypeName, int connector);
// "In_3 (GPIO 5)", or "GPIO 5" for a GPIO the board type does not bring out.
[[nodiscard]] std::string portLabel(std::string_view boardTypeName, int gpio);

} // namespace ppucconfig::model
