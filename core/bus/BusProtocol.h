#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "value/Value.h"

namespace ppucconfig::bus {

// ppuc's ppuc-bus, the tool's way to the boards on the bus (docs/BOARDS.md, ppuc
// docs/PPUC_BUS.md): one JSON command per line on its stdin, one JSON event per line on its
// stdout. This is the reading and writing of those lines, without Qt and without a process.

// One line ppuc-bus wrote. `ev` names it; `id` is the command it answers (0 for none).
struct Event {
    std::string ev;
    int64_t id = 0;
    value::Value object;

    [[nodiscard]] std::string text(std::string_view key) const;
    [[nodiscard]] int64_t integer(std::string_view key, int64_t fallback = -1) const;
    [[nodiscard]] bool flag(std::string_view key) const;
};

// Nothing for a line that is not a JSON object with "ev".
[[nodiscard]] std::optional<Event> parseEvent(std::string_view line);

// An argument of a command: a string, a number or a flag.
struct Argument {
    std::string key;
    enum class Kind { String, Integer, Flag } kind = Kind::String;
    std::string text;
    int64_t number = 0;
    bool flag = false;
};
[[nodiscard]] Argument arg(std::string key, std::string text);
[[nodiscard]] Argument arg(std::string key, const char* text);
[[nodiscard]] Argument arg(std::string key, int64_t number);
[[nodiscard]] Argument arg(std::string key, int number);
[[nodiscard]] Argument flagArg(std::string key, bool flag);

// One command line, without its newline: {"cmd":…,"id":…,…}.
[[nodiscard]] std::string command(std::string_view cmd, int64_t id,
                                  const std::vector<Argument>& args = {});

// What a board said about itself (ev "board", and the scan is eight of them).
struct BoardReport {
    int board = -1;
    bool responded = false;
    std::string type;
    std::string firmware;
    std::string buildId;
    std::string adminProtocol;
    int capabilities = 0;
    // Its type ran on real hardware (io-boards' BoardTypeValidatedOnHardware()).
    bool validated = false;
};
[[nodiscard]] BoardReport boardReport(const Event& event);

// A board's own counters and gate (ev "stats").
struct BoardStats {
    int board = -1;
    bool responded = false;
    bool powerOn = false;
    bool coinDoorClosed = false;
    int resetCause = 0;
    std::string lastStart;
    int64_t rxFrames = 0;
    int64_t rxCrcFail = 0;
    int64_t txFrames = 0;
    int64_t selected = 0;
};
[[nodiscard]] BoardStats boardStats(const Event& event);

// A board's named diagnostics counters (ev "diagnostics").
struct BoardDiagnostics {
    int board = -1;
    bool responded = false;
    std::vector<std::pair<std::string, int64_t>> fields;
};
[[nodiscard]] BoardDiagnostics boardDiagnostics(const Event& event);

// What an update would do to one board (ev "plan"): ppuc's FirmwarePolicy decides, this only
// carries it. Decisions: update, noAnswer, noImage, otherType, upToDate, otherBuild,
// boardNewer, notValidated.
struct PlanEntry {
    int board = -1;
    std::string decision;
    std::string from;
    std::string fromBuild;
    std::string to;
    std::string toBuild;
    std::string image;
};
[[nodiscard]] PlanEntry planEntry(const Event& event);

// The devices of a bench (ev "bench"): libppuc's view of the game folder.
struct BenchDevice {
    int number = 0;
    int board = 0;
    int port = 0;
    std::string description;
    // Coils: the pulse the bench gives it (maxPulseTime, at most maxPulseMs).
    int pulseMs = 0;
    // Switches: closed when the bench started.
    bool closed = false;
};
struct Bench {
    std::vector<BenchDevice> coils;
    std::vector<BenchDevice> switches;
    std::vector<BenchDevice> lamps;
    int maxPulseMs = 0;
};
[[nodiscard]] Bench bench(const Event& event);

// "0.5.12" as io-boards' FirmwareOrdinal() counts it; 0 when it is not x.y.z.
[[nodiscard]] uint32_t firmwareOrdinal(std::string_view version);

// A firmware file's name, "<board type>-<x.y.z>[+<build id>].uf2" as io-boards' CI and ppuc's
// build name them; nothing for any other name. The type is not checked against the known ones:
// ppuc-bus does that, and refuses what it does not know.
struct FirmwareName {
    std::string type;
    std::string version;
    std::string buildId;
};
[[nodiscard]] std::optional<FirmwareName> parseFirmwareName(std::string_view fileName);
// The newest version per board type among file names.
[[nodiscard]] std::map<std::string, std::string> newestFirmware(
    const std::vector<std::string>& fileNames);

// The board's firmware to know these; older firmware ignores them or resyncs on them.
inline constexpr uint32_t kDiagnosticsFirmware = (0u << 16) | (5u << 8) | 7u;
inline constexpr uint32_t kGiProgramFirmware = (0u << 16) | (5u << 8) | 9u;
inline constexpr uint32_t kFastFlipSwitchFirmware = (0u << 16) | (5u << 8) | 10u;
inline constexpr uint32_t kLampColorFirmware = (0u << 16) | (5u << 8) | 11u;
// LEDs that mix three lamps (model/Lamps.h).
inline constexpr uint32_t kMixedLampsFirmware = (0u << 16) | (5u << 8) | 16u;

} // namespace ppucconfig::bus
