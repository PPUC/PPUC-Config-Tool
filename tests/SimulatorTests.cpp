// The Virtual Machine's live state (sim/MachineState.h): lines of io-boards' simulator state API,
// as ppuc-io-sim writes them, and what the views read from them.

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

} // namespace

void runSimulatorTests()
{
    testStateFromLines();
    testLiveMap();
    testRunIssues();
}
