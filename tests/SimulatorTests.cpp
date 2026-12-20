// The Virtual Machine's live state (sim/MachineState.h): lines of io-boards' simulator state API,
// as ppuc-io-sim writes them, and what the views read from them.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "TestSupport.h"
#include "io/Json.h"
#include "model/Game.h"
#include "runtime/GameFolderImport.h"
#include "sim/FrameDecode.h"
#include "sim/MachineState.h"

using namespace ppucconfig;
using sim::Event;
using sim::MachineState;
using test::expect;

namespace {

model::Game minimal()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    return std::move(*imported.game);
}

std::string idOf(const model::Game& game, model::ComponentKind kind, int64_t number)
{
    for (const model::Component* component : game.ofKind(kind)) {
        if (model::intField(component->fields, "number") == number) {
            return component->id;
        }
    }
    test::fail("no component numbered " + std::to_string(number));
}

// Board 2 of the minimal game: switch 112 is the fast switch of coil 45 on GPIO 19.
const char* const kRun[] = {
    R"({"seq":1,"t":0.010000,"board":2,"ev":"board","address":2,"type":"IO_16_8_1","fw":"0.4.0","pio":"fifo","diodes":true})",
    R"({"seq":2,"t":0.020000,"board":2,"ev":"boardState","type":"IO_16_8_1","state":"running","lastStart":"power-on"})",
    R"({"seq":3,"t":0.500000,"board":2,"ev":"wiring","switches":[112,111],"outputs":[{"pin":19,"number":45,"role":"coil","power":255,"minPulseTime":0,"maxPulseTime":40,"holdPower":0,"fastSwitch":112}],"lamps":[]})",
    R"({"seq":4,"t":0.600000,"ev":"host","connected":true})",
    R"({"seq":5,"t":1.000000,"board":2,"ev":"switch","number":112,"closed":true,"pin":3})",
    R"({"seq":6,"t":1.000300,"board":2,"ev":"pin","pin":19,"value":255,"range":255,"role":"coil","number":45})",
    R"({"seq":7,"t":1.000400,"board":2,"ev":"pin","pin":19,"value":200,"range":255,"role":"coil","number":45})",
    R"({"seq":8,"t":1.040300,"board":2,"ev":"pin","pin":19,"value":0,"range":255,"role":"coil","number":45,"onMs":40})",
    R"({"seq":9,"t":1.050000,"board":2,"ev":"leds","pin":29,"count":3,"pixels":{"0":"ff8000","1":"000000"}})",
    R"({"seq":10,"t":1.100000,"board":2,"ev":"switch","number":112,"closed":false,"pin":3})",
    R"({"seq":11,"t":1.200000,"ev":"bus","hostBytesPerSec":3000,"boardBytesPerSec":5506,"wireLoad":0.340,"outputFramesPerSec":250.0,"chainUs":1013,"chainUsMax":1062,"collisions":0,"pacing":true})",
    R"({"seq":12,"t":2.000000,"board":2,"ev":"finding","kind":"switchNotWired","number":77})",
    R"({"seq":13,"t":2.100000,"board":2,"ev":"finding","kind":"switchNotWired","number":77})",
};

void testStateFromLines()
{
    MachineState state;
    for (const char* line : kRun) {
        state.apply(line);
    }
    expect(!state.apply("not json"), "a line that is not JSON changes nothing");
    expect(state.boards().count(2) == 1, "board 2 is known");
    const sim::Board& board = state.boards().at(2);
    expect(board.type == "IO_16_8_1" && board.state == "running" && board.pio == "fifo",
        "the board's type, state and PIO mode");
    expect(board.outputs.size() == 1 && board.outputs[0].fastSwitch == 112,
        "the wiring: coil 45 with its fast switch");
    expect(!state.outputOn(2, 19), "the coil is off again");
    expect(state.closedSwitches().empty(), "the switch is open again");
    expect(state.bus().framesPerSecond > 249 && state.bus().host, "the bus and its host");
    expect(state.findings().size() == 1, "one finding, not repeated");

    // A change of power is not an event; on and off are.
    int outputs = 0;
    for (const Event& e : state.journal()) {
        outputs += e.kind == Event::Kind::Output ? 1 : 0;
    }
    expect(outputs == 2, "the coil's on and off are in the journal, not its hold level");

    // Cause and effect: the board fired the coil for its fast switch, and it went off by itself.
    const Event* on = state.event(6);
    expect(on && on->cause == 5 && on->origin == Event::Origin::Board,
        "the coil followed from the switch, on its board");
    const Event* off = state.event(8);
    expect(off && off->cause == 6 && off->onMs == 40, "the coil went off after 40 ms");
    const auto effects = state.effectsOf(5);
    expect(effects.size() == 2 && effects[0]->seq == 6 && effects[1]->seq == 8,
        "the switch's effects: on, then off");
}

void testLiveMap()
{
    const model::Game game = minimal();
    const sim::LiveMap map(game);
    MachineState state;
    for (int i = 0; i < 6; ++i) {
        state.apply(kRun[i]);
    }
    const std::string button = idOf(game, model::ComponentKind::Switch, 112);
    const std::string coil = idOf(game, model::ComponentKind::Output, 45);
    expect(map.switchNumber(button) == 112, "a switch component's number");
    expect(map.boardPin(coil) == std::make_pair(2, 19), "an output's board and pin");
    expect(map.outputComponent(2, 19) == coil, "the component on a board's pin");
    expect(map.isActive(state, button) && map.isActive(state, coil),
        "the pressed switch and the fired coil are active");
    const Event* on = state.event(6);
    expect(on && map.componentsOf(*on) == std::vector<std::string> { coil },
        "an output event is about its component");
    state.apply(kRun[8]);
    state.apply(kRun[9]);
    for (const model::Component* led : game.ofKind(model::ComponentKind::Led)) {
        if (model::intField(led->fields, "ledNumber", -1) == 0) {
            expect(map.ledColor(state, led->id) == "ff8000", "an LED's colour");
        }
        if (model::intField(led->fields, "ledNumber", -1) == 1) {
            expect(!map.isActive(state, led->id), "a dark LED");
        }
    }
    expect(!map.isActive(state, button), "the released switch");
}

void testRunIssues()
{
    const model::Game game = minimal();
    const sim::LiveMap map(game);
    MachineState state;
    for (const char* line : kRun) {
        state.apply(line);
    }
    std::vector<validate::Issue> issues = sim::runIssues(state, map);
    expect(issues.size() == 1 && issues[0].message.find("switch 77") != std::string::npos
            && issues[0].severity == validate::Severity::Warning,
        "a switch no board serves is an issue, once");
    // Coil 45's fast switch 112 is not on board 2 any more: it can never fire.
    state.apply(
        R"({"seq":20,"t":3.0,"board":2,"ev":"wiring","switches":[111],"outputs":[{"pin":19,"number":45,"role":"coil","power":255,"minPulseTime":0,"maxPulseTime":40,"holdPower":0,"fastSwitch":112}],"lamps":[]})");
    issues = sim::runIssues(state, map);
    expect(issues.size() == 2
            && issues[1].componentId == idOf(game, model::ComponentKind::Output, 45)
            && issues[1].message.find("fast switch 112") != std::string::npos,
        "a fast switch on another board is an issue of the coil");
}

// The trace: every change of every signal, from the start, as a logic analyser keeps it.
// What a board refused, named; a damaged frame and a collision are the bus, not a setting.
void testBusFindings()
{
    const model::Game game = minimal();
    const sim::LiveMap map(game);
    expect(sim::configSetting(112, 3, 84, 0) == "PWM output 3, max pulse time 0",
        "a refused tuple in words");
    expect(sim::configSetting(115, 0, 77, 5) == "switch 0, debounce time 5",
        "a key's name by its topic");
    MachineState state;
    for (int i = 0; i < 3; ++i) {
        state.apply(kRun[i]);
    }
    state.apply(
        R"({"seq":40,"t":1.0,"board":2,"ev":"finding","kind":"configRefused","topic":112,"index":3,"key":84,"value":0})");
    state.apply(
        R"({"seq":41,"t":1.1,"board":2,"ev":"finding","kind":"frameDamaged","crcFailures":1})");
    state.apply(
        R"({"seq":42,"t":1.2,"board":2,"ev":"finding","kind":"frameDamaged","crcFailures":2})");
    state.apply(
        R"({"seq":43,"t":1.3,"ev":"bus","outputFramesPerSec":250.0,"wireLoad":0.3,"chainUs":1000,"collisions":2})");
    const std::vector<validate::Issue> issues = sim::runIssues(state, map);
    auto has = [&](const std::string& text) {
        return std::count_if(issues.begin(), issues.end(), [&](const validate::Issue& issue) {
            return issue.message.find(text) != std::string::npos;
        });
    };
    expect(has("refused a setting it cannot do: PWM output 3, max pulse time 0") == 1,
        "the refusal names the setting");
    expect(has("damaged frames") == 1, "damaged frames once per board, not a refusal");
    expect(has("2 collision(s) on the bus") == 1, "the collisions");
    expect(has("answered late") == 0, "collisions without a late answer stay bus collisions");

    // A board 30 ms late with its answer (a real one takes under a millisecond): the host's
    // next frame and the late answer collide. The computer, not the bus.
    MachineState late;
    for (int i = 0; i < 3; ++i) {
        late.apply(kRun[i]);
    }
    int seq = 50;
    auto frame = [&](int board, double start, const char* type, int next, bool collision) {
        std::string line = "{\"seq\":" + std::to_string(seq++) + ",\"t\":" + std::to_string(start);
        if (board >= 0) {
            line += ",\"board\":" + std::to_string(board);
        }
        line += ",\"ev\":\"frame\",\"start\":" + std::to_string(start)
            + ",\"us\":440,\"len\":11,\"type\":\"" + type + "\",\"crc\":"
            + (collision ? "false" : "true") + ",\"collision\":" + (collision ? "true" : "false")
            + ",\"next\":" + std::to_string(next) + ",\"fseq\":1,\"epoch\":1,\"flags\":0,\"hex\":\"\"}";
        expect(late.apply(line), "a frame is applied");
    };
    frame(-1, 2.000, "output", 1, false);
    frame(1, 2.001, "noChange", 2, false);
    frame(2, 2.032, "collision", -1, true);
    frame(-1, 2.0321, "collision", -1, true);
    late.apply(
        R"({"seq":60,"t":2.1,"board":1,"ev":"finding","kind":"frameDamaged","crcFailures":1})");
    late.apply(
        R"({"seq":61,"t":2.2,"ev":"bus","outputFramesPerSec":250.0,"wireLoad":0.3,"chainUs":1000,"collisions":1})");
    const std::vector<validate::Issue> lateIssues = sim::runIssues(late, map);
    auto lateHas = [&](const std::string& text) {
        return std::count_if(lateIssues.begin(), lateIssues.end(),
            [&](const validate::Issue& issue) { return issue.message.find(text) != std::string::npos; });
    };
    expect(lateHas("1 collision(s) on the bus, each after the simulator answered late (up to 30 ms")
            == 1,
        "a collision after a late answer is the simulator's");
    expect(lateHas("damaged frames") == 0, "and not every board's damaged frames");
}

void testTrace()
{
    MachineState state;
    for (const char* line : kRun) {
        state.apply(line);
    }
    using Key = sim::ChannelKey;
    const Key coil { Key::Kind::Output, 2, 19, -1, -1 };
    const sim::Channel* c = state.channel(coil);
    expect(c && c->samples.size() == 3 && c->role == "coil" && c->number == 45 && c->range == 255,
        "the coil's every level: full power, hold, off");
    expect(state.valueAt(coil, 1.0002) == std::nullopt, "nothing known before its first change");
    expect(state.valueAt(coil, 1.0003) == 255u && state.valueAt(coil, 1.02) == 200u
            && state.valueAt(coil, 5.0) == 0u,
        "its value at a time");
    const Key button { Key::Kind::Switch, -1, -1, -1, 112 };
    expect(state.channel(button) && state.channel(button)->samples.size() == 2
            && state.channel(button)->board == 2,
        "the switch closed and opened, on board 2");
    const Key lit { Key::Kind::Led, 2, 29, 0, -1 };
    const Key dark { Key::Kind::Led, 2, 29, 1, -1 };
    expect(state.valueAt(lit, 1.06) == 0xff8000u && state.valueAt(dark, 1.06) == 0u,
        "an LED's colour, and a dark one");
    state.apply(
        R"({"seq":30,"t":1.3,"board":2,"ev":"leds","pin":29,"count":3,"pixels":{"0":"ff8000","1":"00000010"}})");
    expect(state.channel(lit)->samples.size() == 1 && state.channel(dark)->samples.size() == 2
            && state.valueAt(dark, 1.4) == 0x000010u,
        "an unchanged LED adds nothing; a changed one its colour without the white byte");
    const Event* fired = state.event(6);
    expect(fired && MachineState::channelOf(*fired) == coil, "an event's channel");

    // A board that stops drives nothing.
    state.apply(R"({"seq":31,"t":1.5,"board":2,"ev":"pin","pin":19,"value":255,"range":255})");
    state.apply(R"({"seq":32,"t":1.6,"board":2,"ev":"boardState","state":"crashed"})");
    expect(state.valueAt(coil, 1.55) == 255u && state.valueAt(coil, 1.7) == 0u,
        "a crashed board's outputs are off");

    // A long run keeps its later half, each channel where it stood.
    MachineState longRun;
    longRun.setTraceLimit(100);
    for (int i = 0; i < 300; ++i) {
        const std::string line = R"({"seq":)" + std::to_string(i + 1) + R"(,"t":)"
            + std::to_string(i * 0.01) + R"(,"board":1,"ev":"pin","pin":5,"value":)"
            + std::to_string(i % 2 ? 0 : 255) + R"(,"range":255})";
        longRun.apply(line);
    }
    const Key toggled { Key::Kind::Output, 1, 5, -1, -1 };
    expect(longRun.traceSize() <= 100 && longRun.traceBegin() > 0, "the older half dropped");
    expect(longRun.channel(toggled)->samples.front().t == longRun.traceBegin()
            && longRun.valueAt(toggled, longRun.traceBegin()).has_value(),
        "the channel starts where the trace does, with its value then");
    expect(longRun.valueAt(toggled, 2.985) == 255u && longRun.valueAt(toggled, 2.995) == 0u,
        "and the latest changes are kept");
}

void testTracks()
{
    const model::Game game = minimal();
    const sim::LiveMap map(game);
    using Key = sim::ChannelKey;
    const std::string coil = idOf(game, model::ComponentKind::Output, 45);
    const std::string button = idOf(game, model::ComponentKind::Switch, 112);
    bool hasCoil = false;
    bool hasButton = false;
    bool hasLed = false;
    for (const sim::LiveMap::Track& track : map.tracks()) {
        hasCoil = hasCoil
            || (track.componentId == coil && track.key == Key { Key::Kind::Output, 2, 19, -1, -1 }
                && track.board == 2);
        hasButton = hasButton
            || (track.componentId == button && track.key.kind == Key::Kind::Switch
                && track.key.number == 112 && track.board == 2);
        hasLed = hasLed || (track.key.kind == Key::Kind::Led && track.key.pin == 29);
    }
    expect(hasCoil && hasButton && hasLed, "the project's coil, switch and LEDs are tracks");
    expect(map.componentOf({ Key::Kind::Output, 2, 19, -1, -1 }) == coil, "a channel's component");
    expect(map.channelOf(button) == Key { Key::Kind::Switch, -1, -1, -1, 112 },
        "a component's channel");
}

// Frames on the wire: kept in time order, summed up in a window (load, chain and cycle times,
// collisions, damaged frames, gaps), and written out as CSV and JSON.
void testFrames()
{
    sim::MachineState state;
    auto frame = [&](double start, int board, const char* type, int length, bool crc,
                     bool collision = false) {
        std::string line = R"({"seq":1,"t":)" + std::to_string(start + 0.001);
        if (board >= 0) {
            line += R"(,"board":)" + std::to_string(board);
        }
        line += R"(,"ev":"frame","start":)" + std::to_string(start) + R"(,"us":)"
            + std::to_string(length * 40) + R"(,"len":)" + std::to_string(length)
            + R"(,"type":")" + type + R"(","crc":)" + (crc ? "true" : "false")
            + R"(,"collision":)" + (collision ? "true" : "false")
            + R"(,"next":0,"fseq":5,"epoch":1,"flags":0,"info":"coils 0; say \"hi\"","hex":"a501"})";
        expect(state.apply(line), "a frame line is applied");
    };
    // Two 4 ms cycles: the host's output frame (13 bytes, 520 us), board 0's answer after
    // 100 us (11 bytes, 440 us); a collision in the second, a damaged frame, a long pause.
    frame(1.000, -1, "output", 13, true);
    frame(1.000620, 0, "switches", 11, true);
    frame(1.004, -1, "output", 13, true);
    frame(1.004520, 0, "collision", 11, false, true);
    frame(1.002, 1, "noChange", 11, false); // told late: sorted in
    frame(1.050, -1, "output", 13, true);
    expect(state.frames().size() == 6 && state.frames()[2].board == 1,
        "frames are kept in the order they were on the wire");
    expect(state.frameSenders() == std::set<int> { -1, 0, 1 }, "the senders seen");
    expect(state.frames()[0].info == "coils 0; say \"hi\"" && state.frames()[0].next == 0,
        "a frame's decoded fields");

    const sim::BusSummary all = sim::summarizeBus(state.frames(), 1.0, 1.06);
    expect(all.frames == 6 && all.bytes == 72, "frames and bytes in the window");
    expect(all.collisions == 1 && all.crcErrors == 1, "a collision and a damaged frame");
    expect(all.cycles == 2 && std::abs(all.cycleMinMs - 4) < 1e-6
            && std::abs(all.cycleMaxMs - 46) < 1e-6,
        "the host's cycle: 4 ms, then 46 ms");
    // Chain 1: output ends 1.000520, board 1's frame ends 1.002440 (after board 0's).
    expect(all.chains == 2 && std::abs(all.chainMaxUs - 1920) < 0.5
            && std::abs(all.chainMinUs - 440) < 0.5,
        "the switch chain from the output frame's end to the last answer");
    expect(std::abs(all.wireLoad - 72 * 40e-6 / 0.06) < 1e-6, "the wire's load");
    expect(std::abs(all.longestGap - (1.050 - 1.004960)) < 1e-6 && all.longGaps == 1,
        "the longest pause, and the one over 10 ms");
    bool host = false;
    for (const sim::BusSummary::Kind& kind : all.kinds) {
        host = host || (kind.board == -1 && kind.type == "output" && kind.frames == 3);
    }
    expect(host && all.kinds.front().board == -1, "frames by sender and type, the host first");

    const sim::BusSummary window = sim::summarizeBus(state.frames(), 1.003, 1.0045);
    expect(window.frames == 1 && window.cycles == 0, "only the frames that start in the window");

    // A reader that fell behind: the simulator skipped frames and says how many.
    expect(state.apply(R"({"seq":2,"t":1.03,"ev":"framesDropped","count":17})"),
        "a framesDropped line is applied");
    expect(state.framesDropped().size() == 1 && state.frames().size() == 6,
        "dropped frames are counted, not added as frames");
    expect(sim::summarizeBus(state.frames(), 1.0, 1.06, state.framesDropped()).framesMissed == 17
            && sim::summarizeBus(state.frames(), 1.0, 1.02, state.framesDropped()).framesMissed
                == 0,
        "the frames the view missed, in the window where it was told");
    const std::string csv = sim::framesCsv(state.frames(), 1.003, 1.0045);
    expect(csv.find("start_s,duration_us,sender") == 0
            && csv.find("1.004000,520,host,output,13,1,0,0,5,1,0,\"coils 0; say \"\"hi\"\"\",a501")
                != std::string::npos,
        "CSV: a header and a line a frame, quotes doubled");
    const std::string json = sim::framesJson(state.frames(), 1.003, 1.0045);
    const io::YamlParseResult parsed = io::parseJson(json);
    expect(parsed.error.empty() && parsed.document.isList()
            && parsed.document.items().size() == 1,
        "JSON: an array of the frames");
    expect(sim::framesJson(state.frames(), 2, 3) == "[]\n", "an empty window");
}

// What the views show at a time of the run, from the recorded changes.
void testStateAtTime()
{
    const model::Game game = minimal();
    const sim::LiveMap map(game);
    sim::MachineState state;
    const char* const lines[] = {
        R"({"seq":1,"t":1.0,"board":2,"ev":"switch","number":112,"closed":true,"pin":3})",
        R"({"seq":2,"t":1.5,"board":2,"ev":"pin","pin":19,"value":255,"range":255,"role":"coil","number":45})",
        R"({"seq":3,"t":1.6,"board":2,"ev":"pin","pin":19,"value":0,"range":255,"role":"coil","number":45})",
        R"({"seq":4,"t":2.0,"board":2,"ev":"leds","pin":29,"count":3,"pixels":{"0":"ff8000"}})",
        R"({"seq":5,"t":3.0,"board":2,"ev":"switch","number":112,"closed":false,"pin":3})",
        R"({"seq":6,"t":3.5,"board":2,"ev":"leds","pin":29,"count":3,"pixels":{"0":"000000"}})",
    };
    for (const char* line : lines) {
        state.apply(line);
    }
    const std::string coil = idOf(game, model::ComponentKind::Output, 45);
    const std::string button = idOf(game, model::ComponentKind::Switch, 112);
    std::string led;
    for (const model::Component* device : game.ofKind(model::ComponentKind::Led)) {
        led = model::intField(device->fields, "ledNumber", -1) == 0 ? device->id : led;
    }
    const model::Component* ledComponent = game.find(led);
    const std::string string = model::textField(ledComponent->fields, "string");
    expect(!map.isActive(state, button) && !map.isActive(state, led), "now all is off");
    expect(map.isActiveAt(state, button, 1.55) && map.isActiveAt(state, coil, 1.55)
            && !map.isActiveAt(state, led, 1.55),
        "at 1.55 s the switch is closed and the coil on");
    expect(!map.isActiveAt(state, coil, 1.7) && !map.isActiveAt(state, button, 0.5),
        "the coil off after its pulse, the switch open before it closed");
    expect(map.ledColorAt(state, led, 2.5) == "ff8000" && map.isActiveAt(state, string, 2.5),
        "at 2.5 s the LED in its colour, its string lit");
    expect(map.ledColorAt(state, led, 3.6).empty() && !map.isActiveAt(state, string, 3.6),
        "and dark again");
}

// A frame in words: the configuration's device and setting by name with its unit, the
// acknowledgement with what it answers, the output and switch bits as the project's devices by
// the mapping frames' numbers, and what changed since the frame before.
void testFrameDecode()
{
    const model::Game game = minimal();
    sim::MachineState state;
    double t = 1.0;
    auto frame = [&](int board, const char* type, std::vector<uint8_t> bytes) {
        std::string hex;
        char pair[3];
        for (const uint8_t b : bytes) {
            std::snprintf(pair, sizeof(pair), "%02x", b);
            hex += pair;
        }
        std::string line = R"({"seq":1,"t":)" + std::to_string(t);
        if (board >= 0) {
            line += R"(,"board":)" + std::to_string(board);
        }
        line += R"(,"ev":"frame","start":)" + std::to_string(t) + R"(,"us":400,"len":)"
            + std::to_string(bytes.size()) + R"(,"type":")" + type
            + R"(","crc":true,"collision":false,"next":-1,"fseq":1,"epoch":1,"flags":0,"hex":")"
            + hex + R"("})";
        t += 0.001;
        expect(state.apply(line), "a frame is applied");
        return state.frames().size() - 1;
    };
    auto header = [](uint8_t type) { return std::vector<uint8_t> { 0xa5, type, 0xff, 1, 1 }; };
    auto with = [](std::vector<uint8_t> head, std::initializer_list<uint8_t> payload) {
        head.insert(head.end(), payload);
        head.push_back(0);
        head.push_back(0);
        return head;
    };
    // The coil on board 2's GPIO 19, its max pulse time, and its acknowledgement.
    frame(-1, "config", with(header(0x08), { 2, 112, 0, 80, 0, 0, 0, 19 }));
    frame(-1, "config", with(header(0x08), { 2, 112, 1, 78, 0, 0, 0, 45 }));
    const std::size_t pulse
        = frame(-1, "config", with(header(0x08), { 2, 112, 4, 84, 0, 0, 0, 30 }));
    const std::size_t ack
        = frame(2, "configAck", with(header(0x0a), { 2, 112, 4, 84, 0, 0, 0, 0 }));
    const sim::FrameText config = sim::describeFrame(state, pulse, &game);
    expect(config.summary
            == "Board 2 · PWM output GPIO 19 (Lower Right Flipper Power (output 45)): max pulse "
               "time = 30 ms",
        "a config frame: its board, its device by name, the setting and its unit");
    expect(sim::describeFrame(state, ack, &game).summary == config.summary + " → accepted",
        "its acknowledgement says what it answers");
    const sim::FrameText bare = sim::describeFrame(state, pulse, nullptr);
    expect(bare.summary == "Board 2 · PWM output GPIO 19, output 45: max pulse time = 30 ms",
        "without a project, numbers");

    // Setup: 2 coil, 8 lamp, 8 switch bits; coil bit 1 is coil 45, lamp bit 0 lamp 11, switch
    // bit 2 switch 112.
    frame(-1, "setup", with(header(0x05), { 0, 2, 0, 8, 0, 8 }));
    const std::size_t map = frame(-1, "mapping", with(header(0x06), { 1, 0, 0, 1, 0, 45 }));
    frame(-1, "mapping", with(header(0x06), { 2, 0, 0, 0, 0, 11 }));
    frame(-1, "mapping", with(header(0x06), { 3, 0, 0, 2, 0, 112 }));
    expect(sim::describeFrame(state, map, &game).summary
            == "Coil bit 1 is Lower Right Flipper Power (coil 45)",
        "a mapping frame: which device a bit is");
    frame(-1, "output", with(header(0x01), { 0x00, 0x00, 0x88, 0x88, 0x80 }));
    const std::size_t on
        = frame(-1, "output", with(header(0x01), { 0x02, 0x01, 0x88, 0x88, 0x80 }));
    const sim::FrameText output = sim::describeFrame(state, on, &game);
    expect(output.summary.find("Coils Lower Right Flipper Power (coil 45); 1 lamp on; GI 8/8/8/8/8")
                == 0
            && output.summary.find("+Lower Right Flipper Power (coil 45), +Shoot Again (lamp 11)")
                != std::string::npos,
        "an output frame: the coils and lamps on by name, and what changed");
    {
        // A flasher LED with the lamp's number (it carries a coil's number) before the lamp:
        // the lamp keeps its name.
        model::Game flashers = game;
        model::Component flasher = *flashers.ofKind(model::ComponentKind::Led).front();
        flasher.id = model::newUuid();
        flasher.fields.set("description", value::Value::string("Left Popper"));
        flasher.fields.set("ledRole", value::Value::string("flasher"));
        flashers.components().insert(flashers.components().begin(), flasher);
        expect(sim::describeFrame(state, on, &flashers).summary.find("+Shoot Again (lamp 11)")
                != std::string::npos,
            "a flasher LED with the same number is not the lamp");
    }
    frame(2, "switches", with(header(0x02), { 1, 1, 0x01, 0, 0x00 }));
    const std::size_t pressed = frame(2, "switches", with(header(0x02), { 1, 1, 0x01, 0, 0x04 }));
    expect(sim::describeFrame(state, pressed, &game).summary
            == "Closed: Lower Right Flipper Button (switch 112); changed +Lower Right Flipper "
               "Button (switch 112)",
        "a switch frame: the closed switches by name, and what changed");
    const std::size_t quiet = frame(2, "noChange", with(header(0x09), { 1, 1, 0x01, 0 }));
    expect(sim::describeFrame(state, quiet, &game).summary == "No switch changed; in sync",
        "no change, and the board's status");
}
} // namespace

void runSimulatorTests()
{
    testStateFromLines();
    testLiveMap();
    testRunIssues();
    testBusFindings();
    testTrace();
    testTracks();
    testFrames();
    testStateAtTime();
    testFrameDecode();
}
