#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "model/Game.h"
#include "validate/Validation.h"

namespace ppucconfig::sim {

// The live state of a machine running on io-boards' board simulator (ppuc-io-sim), read from the
// simulator's state API: one JSON object per line (io-boards docs/SIMULATOR.md, "State API").
// The three views of the Virtual Machine page (playfield, wiring, timeline) all draw this one
// state, so they always agree; none keeps a state of its own.
//
// It knows nothing of sockets or processes: the window feeds it lines, a test feeds it lines.

// One thing that happened, in the simulator's order.
struct Event {
    enum class Kind {
        // A switch the simulator was told to close or open (number, closed; board and pin or
        // matrix position).
        Switch,
        // An output changed (board, pin, value of range; role and number when configured;
        // onMs when it went off).
        Output,
        // A lamp of a lamp matrix (number, on).
        Lamp,
        // A board started, crashed, rebooted or was switched off.
        Board,
        // Something the simulator found (finding; text).
        Finding,
        // The host came to the bus or left it.
        Host,
    };
    Kind kind = Kind::Switch;
    uint64_t seq = 0;
    // Seconds since the simulator started.
    double t = 0;
    int board = -1;
    int pin = -1;
    int position = -1;
    int number = -1;
    // An output's role as the board was configured: coil, flasher, lamp, motor, shaker, ...
    std::string role;
    uint32_t value = 0;
    uint32_t range = 1;
    // Switch: closed. Output: on (value above 0). Lamp: on.
    bool on = false;
    int64_t onMs = -1;
    // Finding: its kind (configRefused, outputStaysOn, ...); Board: its state.
    std::string what;
    // The event this one followed from, 0 when none is known: an output fired by its board for
    // a fast switch, an output that went on after a switch (through the game), an output going
    // off after it went on.
    uint64_t cause = 0;
    enum class Origin { Unknown, Board, Game };
    // Why `cause`: the board itself (fast switch, a pulse's end) or the game on the host.
    Origin origin = Origin::Unknown;
};

// An output as the board was configured with it (the `wiring` event).
struct WiredOutput {
    int pin = -1;
    int number = -1;
    std::string role;
    int maxPulseTime = 0;
    int fastSwitch = 0;
};

struct Board {
    int address = -1;
    std::string type;
    // running, off, crashed; empty until the simulator said.
    std::string state;
    // fifo or interpreter.
    std::string pio;
    bool diodes = true;
    std::vector<int> switches;
    std::vector<WiredOutput> outputs;
    // Outputs by pin: their value and range now.
    std::map<int, std::pair<uint32_t, uint32_t>> levels;
    // Inputs closed now, by pin; matrix positions closed now.
    std::set<int> closedPins;
    std::set<int> closedPositions;
    // WS2812 strings by pin: pixel index to colour, "rrggbb".
    std::map<int, std::map<int, std::string>> leds;
};

struct Bus {
    double framesPerSecond = 0;
    double wireLoad = 0;
    double chainUs = 0;
    int collisions = 0;
    bool host = false;
};

class MachineState {
public:
    // Applies one line of the state API; false when it changed nothing or was not understood.
    bool apply(std::string_view line);
    void clear();

    [[nodiscard]] const std::map<int, Board>& boards() const { return m_boards; }
    [[nodiscard]] const Bus& bus() const { return m_bus; }
    // What happened, oldest first, up to kJournalSize events.
    [[nodiscard]] const std::deque<Event>& journal() const { return m_journal; }
    [[nodiscard]] const Event* event(uint64_t seq) const;
    // Every finding of the run, in order, without repeats of one finding for one thing.
    [[nodiscard]] const std::vector<Event>& findings() const { return m_findings; }
    // Switches closed now, by number.
    [[nodiscard]] const std::set<int>& closedSwitches() const { return m_closed; }
    // Whether an output is on now (value above 0), by board and pin.
    [[nodiscard]] bool outputOn(int board, int pin) const;
    [[nodiscard]] double now() const { return m_now; }

    // The events that followed from one, directly or through others, in order.
    [[nodiscard]] std::vector<const Event*> effectsOf(uint64_t seq) const;

    static constexpr std::size_t kJournalSize = 5000;

private:
    void record(Event event);
    void link(Event& event) const;

    std::map<int, Board> m_boards;
    Bus m_bus;
    std::deque<Event> m_journal;
    std::vector<Event> m_findings;
    std::set<int> m_closed;
    double m_now = 0;
};

// Where the live state meets the project: which component a switch, an output or a lamp of the
// simulator is, so a view can colour the component's dot or wire and a selection is the same in
// every view.
class LiveMap {
public:
    explicit LiveMap(const model::Game& game);

    // The components of a switch number (a switch, a matrix switch).
    [[nodiscard]] std::vector<std::string> switchComponents(int number) const;
    // The output component on a board's pin (by the board's bus number), or empty.
    [[nodiscard]] std::string outputComponent(int board, int pin) const;
    // A board component by its bus number, or empty.
    [[nodiscard]] std::string boardComponent(int board) const;
    // The components one event is about.
    [[nodiscard]] std::vector<std::string> componentsOf(const Event& event) const;
    // A switch component's number, or -1.
    [[nodiscard]] int switchNumber(const std::string& componentId) const;
    // The board's bus number and the pin of a switch or output component; {-1, -1} for none.
    [[nodiscard]] std::pair<int, int> boardPin(const std::string& componentId) const;
    // Whether a component is lit, closed or on in a state.
    [[nodiscard]] bool isActive(const MachineState& state, const std::string& componentId) const;
    // An LED's colour now ("rrggbb"), empty when it is dark or not an LED.
    [[nodiscard]] std::string ledColor(
        const MachineState& state, const std::string& componentId) const;

private:
    std::map<int, std::vector<std::string>> m_switches;
    std::map<std::pair<int, int>, std::string> m_outputs;
    std::map<int, std::string> m_boards;
    std::map<std::string, int> m_switchNumbers;
    std::map<std::string, std::pair<int, int>> m_pins;
    std::map<std::string, model::ComponentKind> m_kinds;
    struct LedPlace {
        int board = -1;
        int pin = -1;
        int index = -1;
    };
    std::map<std::string, LedPlace> m_leds;
};

// What a run found, as issues for the Issues list (warnings): the simulator's findings, and what
// the boards were configured with that cannot work, such as a fast switch on another board than
// the coil it fires.
[[nodiscard]] std::vector<validate::Issue> runIssues(const MachineState& state, const LiveMap& map);

} // namespace ppucconfig::sim
