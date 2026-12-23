#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "text/Message.h"

namespace ppucconfig::model {

// A connector pin of a board type and the RP2040 GPIO behind it. The runtime files name a
// device's GPIO ("port"); the tool shows the connector number, as config-tool does (1 to 25).
// What a pin can carry (config-tool's BoardCapacity, from io-boards/src/PPUCBoardTypes.h).
enum class PinRole {
    // A switch input; on an IO_16_8_1 also a low-power output.
    Input,
    // A PWM output.
    Output,
    // A lamp driver of a lamp matrix board: lamps only, no PWM.
    Lamp,
    // The WS2812 connector.
    Led,
};

struct BoardPin {
    // config-tool's pin number: the connector position its forms and content count by.
    int connector = 0;
    int gpio = 0;
    PinRole role = PinRole::Input;
};

// The matrix a board type can run: its columns and the row counts it takes.
struct MatrixCapacity {
    int columns = 0;
    int minRows = 0;
    int maxRows = 0;
    // Only these row counts when not empty (an IO_16_8_1 scans 4 or 8 rows).
    std::vector<int> rows;
};

// The board types and their pins, from config-tool's boards/*.php (traced from the KiCad
// schematics there). What a pin may be used for is io-boards' to say
// (io-boards/src/PPUCBoardTypes.h, checked by libppuc-check), not this table's.
struct BoardType {
    std::string name;
    std::vector<BoardPin> pins;
    std::optional<MatrixCapacity> switchMatrix;
    std::optional<MatrixCapacity> lampMatrix;
    // Whether its inputs double as low-power outputs (IO_16_8_1).
    bool inputsAreOutputs = false;
    // How many of the address DIP switch's positions the firmware reads, from switch 1 up
    // (io-boards' IOBoardController::initializeBoardIdentity()).
    int addressBits = 3;
};

// The address DIP switch: four positions, ADDRESS 1 to 4 on the PCB, read through a resistor
// ladder on GPIO 28 by every board type. The number is binary with switch 1 the lowest bit and
// ON a 1. The firmware drops switch 4 (it once turned on USB debugging), so the boards take 0 to
// 7, as many as the bus has (kMaxBoards in io-boards' PPUCProtocolV2.h); switch 4 stays OFF.
inline constexpr int kAddressSwitchCount = 4;

struct AddressSwitch {
    // As printed on the PCB, 1 to 4.
    int label = 0;
    bool on = false;
    // Whether the firmware reads it; one it does not is set OFF.
    bool read = true;
};

// What goes on a pin, for the capability checks.
enum class DeviceUse { Switch, Output, Lamp, LedString };

[[nodiscard]] const std::vector<BoardType>& boardTypes();
// The PPUC/CPU, the bus master with a Raspberry Pi: no I/O board, so not among boardTypes(), but
// with four LED ports. Its LED strings are the machine's cpuLedStripes, their port 21 to 24.
inline constexpr std::string_view kCpuTypeName = "PPUC/CPU";
// How many segments an LED string on it can have (WS2812FX's MAX_NUM_SEGMENTS).
inline constexpr std::size_t kMaxCpuLedSegments = 10;
// The type of the name; IO_16_8_1 for an empty name, as libppuc judges a board without a type.
// kCpuTypeName gives the PPUC/CPU's ports.
[[nodiscard]] const BoardType* boardType(std::string_view name);
// The GPIO of config-tool's pin number on a board type; nothing for a pin the type does not have.
[[nodiscard]] std::optional<int> gpioOfConnector(std::string_view boardTypeName, int connector);
// Why a device of the use cannot go on the GPIO of the board type; empty when it can. A board
// type the tool does not know is not judged (libppuc judges it as an IO_16_8_1).
[[nodiscard]] text::Message pinRefusal(std::string_view boardTypeName, DeviceUse use, int gpio);
// The GPIOs of a board type a device of the use can go on, in connector order.
[[nodiscard]] std::vector<int> usablePins(std::string_view boardTypeName, DeviceUse use);
// Why the board type cannot run a matrix with the rows; empty when it can.
[[nodiscard]] text::Message matrixRefusal(std::string_view boardTypeName, bool lampMatrix,
                                          int rows);
// How many positions such a matrix has; 0 when the board type cannot run it.
[[nodiscard]] int matrixPositions(std::string_view boardTypeName, bool lampMatrix, int rows);
// The highest board number the board type's address switch can be set to. A type the tool does
// not know is taken to have the address switch every PPUC board has.
[[nodiscard]] int highestAddress(std::string_view boardTypeName);
// How the address switch of a board of the type is set for the number, switch 1 first; empty when
// the number cannot be set on it (addressRefusal() says why).
[[nodiscard]] std::vector<AddressSwitch> addressSwitches(std::string_view boardTypeName,
                                                         int64_t number);
// Why the number cannot be set on the address switch of a board of the type; empty when it can.
[[nodiscard]] text::Message addressRefusal(std::string_view boardTypeName, int64_t number);

// The connector number of the GPIO, as config-tool counts them ("3"), or "GPIO 5" for a GPIO
// the board type does not bring out.
[[nodiscard]] std::string portLabel(std::string_view boardTypeName, int gpio);

} // namespace ppucconfig::model
