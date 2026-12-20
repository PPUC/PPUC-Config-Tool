// The Virtual Machine's live state (sim/MachineState.h): lines of io-boards' simulator state API,
// as ppuc-io-sim writes them, and what the views read from them.

#include <algorithm>
#include <string>

#include "TestSupport.h"
#include "model/Game.h"
#include "runtime/GameFolderImport.h"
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
} // namespace

void runSimulatorTests()
{
    testStateFromLines();
    testLiveMap();
    testRunIssues();
    testBusFindings();
    testTrace();
    testTracks();
}
