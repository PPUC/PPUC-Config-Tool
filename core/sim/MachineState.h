#pragma once

#include <algorithm>
#include <compare>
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
    // configRefused and boardError: the configuration tuple the board refused (io-boards
    // Event.h's CONFIG_TOPIC_*), -1 when not said.
    int topic = -1;
    int topicIndex = -1;
    int key = -1;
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

// One signal of the run, as a logic analyser keeps it: every change from the start, not only
// on and off. A switch and a lamp of the lamp matrix by their number, an output by its board and
// GPIO, an LED by its board, the GPIO of its string and its place on it.
struct ChannelKey {
    enum class Kind { Switch, Output, Lamp, Led };
    Kind kind = Kind::Switch;
    int board = -1;
    int pin = -1;
    int index = -1;
    int number = -1;
    auto operator<=>(const ChannelKey&) const = default;
};

struct Sample {
    double t = 0;
    // Switch and lamp: 1 closed or on, 0 not. Output: its value of the channel's range. LED: its
    // colour as 0xRRGGBB (white bytes left out).
    uint32_t value = 0;
};

struct Channel {
    ChannelKey key;
    // The board it was seen on, for a switch or a lamp too; -1 when none.
    int board = -1;
    // An output's role and number as its board was configured (coil, flasher, lamp, ...).
    std::string role;
    int number = -1;
    uint32_t range = 1;
    // In time order, each a change.
    std::vector<Sample> samples;
};

// One frame on the bus wire, as io-boards' simulator decoded it (its `frame` events, asked for
// with {"cmd":"frames","on":true}).
struct Frame {
    // When its first byte started on the wire and how long it took, in seconds.
    double start = 0;
    double duration = 0;
    // The sender: a board's address, -1 for the host.
    int board = -1;
    // output, switches, noChange, config, configAck, setup, mapping, admin, ...; collision for a
    // chunk two senders garbled, noise for bytes that are no frame.
    std::string type;
    bool crc = false;
    bool collision = false;
    int length = 0;
    // The header of a whole frame, -1 when not known: the board the switch token goes to, the
    // sequence number, the epoch and the flags.
    int next = -1;
    int sequence = -1;
    int epoch = -1;
    int flags = -1;
    // What it says, in a few words, when its CRC is right.
    std::string info;
    // Its bytes, two hex digits each.
    std::string hex;
    // A collision, a damaged frame or noise.
    [[nodiscard]] bool bad() const { return collision || !crc; }
};

// A frame's bytes, from its hex.
[[nodiscard]] std::vector<uint8_t> frameBytes(const Frame& frame);

// What the host's setup and mapping frames told the boards: how many coil, lamp and switch bits
// the output and switch frames carry, and which device number each bit is.
struct BusMapping {
    int coilBits = 24;
    int lampBits = 64;
    int switchBits = 64;
    // By domain (1 coil, 2 lamp, 3 switch), the bit's index to the device number.
    std::map<int, std::map<int, int>> numbers;
};

// What the bus did in a window of time.
struct BusSummary {
    double from = 0;
    double to = 0;
    std::size_t frames = 0;
    std::size_t bytes = 0;
    // The time something was on the wire, of the window.
    double wireLoad = 0;
    struct Kind {
        int board = -1;
        std::string type;
        std::size_t frames = 0;
        std::size_t bytes = 0;
    };
    // Frames by sender (host first) and type.
    std::vector<Kind> kinds;
    std::size_t collisions = 0;
    std::size_t crcErrors = 0;
    std::size_t noise = 0;
    // The switch chain: from the end of the host's output frame to the end of the last board
    // frame before the host's next output frame, in microseconds.
    std::size_t chains = 0;
    double chainMinUs = 0;
    double chainAvgUs = 0;
    double chainMaxUs = 0;
    // From one output frame of the host to the next, in milliseconds.
    std::size_t cycles = 0;
    double cycleMinMs = 0;
    double cycleAvgMs = 0;
    double cycleMaxMs = 0;
    // Quiet on the wire: the longest pause and where it began, and the pauses of more than
    // kLongGap seconds.
    double longestGap = 0;
    double longestGapAt = 0;
    std::size_t longGaps = 0;
    static constexpr double kLongGap = 0.010;
    // Frames the simulator did not tell because this reader was behind (its framesDropped
    // events in the window). The bus itself ran on; only the view has a hole.
    uint64_t framesMissed = 0;
};

// The simulator skipped `count` frame events before `t` for a reader that fell behind.
struct FramesDropped {
    double t = 0;
    uint64_t count = 0;
};

// The bus activity of the frames that started in [from, to].
[[nodiscard]] BusSummary summarizeBus(const std::deque<Frame>& frames, double from, double to,
    const std::vector<FramesDropped>& dropped = {});
// Those frames, one a line, for a spreadsheet; and as a JSON array.
[[nodiscard]] std::string framesCsv(const std::deque<Frame>& frames, double from, double to);
[[nodiscard]] std::string framesJson(const std::deque<Frame>& frames, double from, double to);
// The first and one past the last frame that started in [from, to].
[[nodiscard]] std::pair<std::size_t, std::size_t> framesBetween(
    const std::deque<Frame>& frames, double from, double to);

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

    // Every signal of the run, with its changes since `traceBegin()`.
    [[nodiscard]] const std::map<ChannelKey, Channel>& channels() const { return m_channels; }
    [[nodiscard]] const Channel* channel(const ChannelKey& key) const;
    // When the kept trace begins: 0, or later once a long run has outgrown `traceLimit()`.
    [[nodiscard]] double traceBegin() const { return m_traceBegin; }
    // A channel's value at a time: the last change at or before it, or nothing before its first.
    [[nodiscard]] std::optional<uint32_t> valueAt(const ChannelKey& key, double t) const;
    // The channel an event is about, if any.
    [[nodiscard]] static std::optional<ChannelKey> channelOf(const Event& event);
    // How many changes the trace keeps, of all channels together. Past it the older half of the
    // run is dropped; each channel keeps its value from where the trace begins.
    [[nodiscard]] std::size_t traceLimit() const { return m_traceLimit; }
    void setTraceLimit(std::size_t limit) { m_traceLimit = std::max<std::size_t>(16, limit); }
    [[nodiscard]] std::size_t traceSize() const { return m_traceSize; }

    // Every frame on the wire since the trace began, in time order, when the simulator was asked
    // for them; at most kFrameSize, past it the older half is dropped.
    [[nodiscard]] const std::deque<Frame>& frames() const { return m_frames; }
    // The senders seen on the wire: -1 the host, then board addresses.
    [[nodiscard]] const std::set<int>& frameSenders() const { return m_frameSenders; }
    // The bit layout the host set up last.
    [[nodiscard]] const BusMapping& busMapping() const { return m_busMapping; }
    // Where the simulator skipped frames because this reader was behind.
    [[nodiscard]] const std::vector<FramesDropped>& framesDropped() const { return m_framesDropped; }
    static constexpr std::size_t kFrameSize = 600000;

    // The events that followed from one, directly or through others, in order.
    [[nodiscard]] std::vector<const Event*> effectsOf(uint64_t seq) const;

    static constexpr std::size_t kJournalSize = 5000;
    static constexpr std::size_t kTraceSize = 2000000;

private:
    void record(Event event);
    Channel& channelFor(const ChannelKey& key, int board);
    void sample(Channel& channel, double t, uint32_t value);
    void trim();
    void link(Event& event) const;

    std::map<int, Board> m_boards;
    Bus m_bus;
    std::deque<Event> m_journal;
    std::vector<Event> m_findings;
    std::set<int> m_closed;
    double m_now = 0;
    std::map<ChannelKey, Channel> m_channels;
    double m_traceBegin = 0;
    std::size_t m_traceSize = 0;
    std::size_t m_traceLimit = kTraceSize;
    std::deque<Frame> m_frames;
    std::set<int> m_frameSenders;
    BusMapping m_busMapping;
    std::vector<FramesDropped> m_framesDropped;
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
    // Whether a component is lit, closed or on in a state. An LED string is lit while any of its
    // LEDs is.
    [[nodiscard]] bool isActive(const MachineState& state, const std::string& componentId) const;
    // An LED's colour now ("rrggbb"), empty when it is dark or not an LED.
    [[nodiscard]] std::string ledColor(
        const MachineState& state, const std::string& componentId) const;
    // The same at a time of the run, from the recorded changes: what the views show when the
    // timeline's cursor went back in time.
    [[nodiscard]] bool isActiveAt(
        const MachineState& state, const std::string& componentId, double t) const;
    [[nodiscard]] std::string ledColorAt(
        const MachineState& state, const std::string& componentId, double t) const;

    // A signal the project knows: its component, where it is, what it does.
    struct Track {
        ChannelKey key;
        std::string componentId;
        int board = -1;
        // An output's type (coil, flasher, lamp, motor, ...) or an LED's role (lamp, flasher, gi,
        // segment, ...).
        std::string role;
        int number = -1;
    };
    // Every switch, output and LED of the project with its channel, so a timeline has its
    // tracks before anything changed.
    [[nodiscard]] const std::vector<Track>& tracks() const { return m_tracks; }
    // The component of a channel, or empty.
    [[nodiscard]] std::string componentOf(const ChannelKey& key) const;
    // The channel of a component, if it has one.
    [[nodiscard]] std::optional<ChannelKey> channelOf(const std::string& componentId) const;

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
    // An LED string's board and data pin.
    std::map<std::string, std::pair<int, int>> m_strings;
    std::vector<Track> m_tracks;
    std::map<ChannelKey, std::string> m_byChannel;
};

// A configuration tuple in words: "PWM output 3, max pulse time 0", from io-boards' Event.h.
[[nodiscard]] std::string configSetting(int topic, int index, int key, uint32_t value);
// A configuration topic's name ("PWM output") and a key's under it ("max pulse time"): several
// keys share a number, the topic says which is meant.
[[nodiscard]] std::string configTopicName(int topic);
[[nodiscard]] std::string configKeyName(int topic, int key);

// What a run found, as issues for the Issues list (warnings): the simulator's findings, and what
// the boards were configured with that cannot work, such as a fast switch on another board than
// the coil it fires.
[[nodiscard]] std::vector<validate::Issue> runIssues(const MachineState& state, const LiveMap& map);

} // namespace ppucconfig::sim
