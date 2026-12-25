// The new game wizard (core/wizard): config-tool's prompt, parser, allocator and builder, and the
// game it makes, which has to be what the validation, the generator and libppuc accept.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <tuple>

#include "TestSupport.h"
#include "io/Yaml.h"
#include "model/BoardTypes.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"
#include "validate/Validation.h"
#include "wizard/DeviceData.h"
#include "wizard/ExtractionPrompt.h"
#include "wizard/GameBuilder.h"
#include "wizard/Platform.h"
#include "wizard/PlayfieldDiagram.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// The JSON of the prompt's own example.
std::string promptExample()
{
    const std::string prompt = wizard::extractionPrompt();
    const std::size_t start = prompt.find("EXAMPLE OF THE SHAPE\n\n");
    expect(start != std::string::npos, "the prompt has an example");
    return prompt.substr(start + std::string("EXAMPLE OF THE SHAPE\n\n").size());
}

// The parse errors of a document, joined, failing when it parses.
std::string errorsOf(const std::string& json)
{
    const wizard::ParseResult result = wizard::parseDeviceData(json);
    expect(!result.data, "refused: " + json);
    expect(!result.errors.empty(), "a refusal says why: " + json);
    std::string text;
    for (const std::string& error : result.errors) {
        text += error + "\n";
    }
    return text;
}

std::string withGame(const std::string& rest)
{
    return R"({ "game": { "title": "T", "platform": "WPC" }, )" + rest + "}";
}

const Component& numbered(const model::Game& game, ComponentKind kind, int64_t number)
{
    for (const Component* component : game.ofKind(kind)) {
        if (model::intField(component->fields, "number") == number) {
            return *component;
        }
    }
    test::fail("no " + std::string(model::kindName(kind)) + " " + std::to_string(number));
}

const Component& boardOf(const model::Game& game, const Component& device)
{
    const Component* board = game.find(model::textField(device.fields, "board"));
    expect(board && board->kind == ComponentKind::Board, "the device is on a board");
    return *board;
}

bool near(double a, double b)
{
    return std::abs(a - b) < 1e-9;
}

void expectLibppucAccepts(const std::string& yaml, const std::string& what)
{
#ifdef PPUC_CONFIG_LIBPPUC_CHECK
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "io-boards.yaml";
    std::ofstream(file) << yaml;
    const std::filesystem::path log = folder.path() / "libppuc.log";
    const std::string command = std::string("\"") + PPUC_CONFIG_LIBPPUC_CHECK + "\" \"" +
                                file.string() + "\" > \"" + log.string() + "\" 2>&1";
    expect(std::system(command.c_str()) == 0,
           "libppuc accepts " + what + ":\n" + io::readTextFile(log).value_or(std::string()));
#else
    (void)yaml;
    std::cout << "skipped: libppuc's check of " << what << " (no libppuc-check)\n";
#endif
}

void prompt()
{
    const std::string text = wizard::extractionPrompt("WPC");
    for (const char* section :
         {"\"game\"", "\"switches\"", "\"coils\"", "\"flippers\"", "\"flashers\"", "\"lamps\"",
          "\"gi\"", "\"diagrams\""}) {
        expect(contains(text, section), std::string("the prompt names the section ") + section);
    }
    for (const std::string& coilClass : wizard::coilClasses()) {
        expect(contains(text, "\"" + coilClass + "\""), "the prompt names the class " + coilClass);
    }
    for (const auto& [number, name] : wizard::directSwitches("WPC")) {
        expect(contains(text, "      " + std::to_string(number) + " = " + name),
               "the prompt lists WPC's direct switch " + name);
    }
    for (const wizard::DiagramKind& kind : wizard::diagramKinds()) {
        expect(contains(text, kind.page), std::string("the prompt names the page ") + kind.page);
    }
    // config-tool's own layout: the rule numbers and the padded tables.
    expect(text.rfind("You are transcribing pages from a pinball machine's operator manual", 0) ==
               0,
           "the prompt starts as config-tool's");
    expect(contains(text, "The machine is a WPC game"), "the prompt names the platform");
    expect(contains(text, "RULES\n\n 1. The numbers are the manual's own."),
           "the rules are numbered as config-tool numbers them");
    expect(contains(text, "\n11. Dedicated or direct switches"), "rule 11 is the direct switches");
    expect(contains(text, "      \"switches\" = Switch Locations\n"),
           "the diagram keys are listed with their pages");
    expect(contains(text, "      \"flipperLeft\"  = playfield x 0, y 0\n"),
           "the corners are listed with their playfield positions");
    expect(text.size() > 2 && text.substr(text.size() - 2) == "}\n",
           "the prompt ends with the example");
    // Congo: a gate on a flasher driver, a post on the upper right flipper channel, and the
    // flipper windings, which the parser looks up in "coils".
    expect(contains(text, "That row is a coil, in \"coils\", with\n    \"class\": \"genPurpose\"."),
           "a coil on a flasher driver is a coil");
    expect(contains(text, "List both windings in \"coils\" as well"),
           "the flipper windings are coils too");
    expect(contains(text, "is no flipper: put its rows in \"coils\" only"),
           "a flipper channel driving something else is no flipper");
    expect(contains(wizard::extractionPrompt("Sys11"),
                    "(unknown for this platform - leave them out)"),
           "a platform without a table says so");
}

void parser()
{
    const wizard::ParseResult example = wizard::parseDeviceData(promptExample());
    std::string errors;
    for (const std::string& error : example.errors) {
        errors += error + "\n";
    }
    expect(example.data.has_value(), "the prompt's own example parses:\n" + errors);
    const wizard::DeviceData& data = *example.data;
    expect(data.game.title == "Dirty Harry" && data.game.platform == "WPC" &&
               data.game.rom == "dh_lx2",
           "the game section");
    expect(data.switches.size() == 7 && data.coils.size() == 7 && data.flippers.size() == 1,
           "every switch, coil and flipper");
    expect(data.flippers[0].powerCoil == 45 && data.flippers[0].holdCoil == 46 &&
               data.flippers[0].buttonSwitch == 112 && data.flippers[0].eosSwitch == 111,
           "the lower flipper's windings move to PinMAME's numbers, its switches are WPC's");
    bool moved = false;
    for (const wizard::CoilEntry& coil : data.coils) {
        moved = moved || (coil.number == 45 && coil.description == "Lower Right Flipper Power");
    }
    expect(moved, "the coil list follows the flipper's renumbering");
    expect(data.switches[6].direct && data.switches[6].location == "cabinet",
           "a direct switch is in the cabinet unless it says otherwise");
    expect(data.switches[0].position && near(data.switches[0].position->x, 0.5) &&
               near(data.switches[0].position->y, 0.3),
           "a position");
    expect(data.diagrams.count("switches") && near(data.diagrams.at("switches").farLeft.y, 0.08),
           "the switch page's corners");

    expect(contains(errorsOf("not json at all ["), "The input is not valid JSON"),
           "text that is not JSON");
    expect(contains(errorsOf(withGame(R"("switchez": [])")),
                    "Unknown top-level section \"switchez\"."),
           "an unknown section");
    expect(contains(errorsOf(withGame(
                        R"("switches": [ { "number": 11, "description": "A", "colour": 1 } ])")),
                    "switches[0] has unknown key \"colour\". Allowed: number, description, opto, "
                    "direct, location, button, position."),
           "an unknown key names the entry and what is allowed");
    expect(contains(errorsOf(withGame(R"("coils": [ { "number": 7, "description": "Knocker",
                                         "class": "huge" } ])")),
                    "coils[0] (\"Knocker\") has solenoid type \"huge\". Expected one of: "
                    "highPower, lowPower, genPurpose."),
           "an unknown solenoid type");
    expect(contains(errorsOf(withGame(R"("coils": [ { "number": 7, "description": "Flash",
                                         "class": "lowPower", "type": "flasher" } ])")),
                    "has device type \"flasher\""),
           "a flasher is no coil");
    expect(contains(errorsOf(withGame(R"("switches": [ { "number": 11, "description": "A" },
                                         { "number": 11, "description": "B" } ])")),
                    "switches[1] (\"B\") reuses switch number 11, already used by \"A\"."),
           "a duplicate number");
    expect(contains(errorsOf(withGame(R"("switches": [ { "number": 9, "description": "Coin",
                                         "direct": true } ])")),
                    "is marked direct but 9 is not a WPC direct switch number. Expected one of: "
                    "1, 2, 3, 4, 5, 6, 7, 8."),
           "a direct switch outside the platform's numbers");
    expect(contains(errorsOf(withGame(R"("lamps": [ { "number": 11, "description": "A",
                                         "position": { "x": 1.5, "y": 0.2 } } ])")),
                    "lamps[0] (\"A\") has a bad position: x is 1.5; positions are fractions of "
                    "the playfield, from 0 to 1."),
           "a position off the playfield");
    expect(contains(errorsOf(withGame(
                        R"("switches": [ { "number": "1.5", "description": "A" } ])")),
                    "switches[0] has no usable number."),
           "a number that is not a whole number");
    expect(contains(errorsOf(withGame(R"("switches": [ { "number": 12, "description": "A",
                                         "opto": "yes" } ])")),
                    "Expected true or false."),
           "a flag that is not one");
    expect(contains(errorsOf(withGame(R"("flippers": [ { "name": "Middle", "position": "middle",
                                         "powerCoil": 1, "holdCoil": 2 } ])")),
                    "flippers[0] (\"Middle\") has powerCoil 1, which is no flipper power "
                    "winding on WPC."),
           "a flipper on no flipper channel");
    expect(contains(errorsOf(withGame(R"("flippers": [ { "name": "LR", "position": "lowerRight",
                                         "powerCoil": 29, "holdCoil": 30 } ])")),
                    "Flipper \"LR\" names powerCoil 29, which is not in the coils section."),
           "a flipper's coils must be listed");
    expect(contains(errorsOf(withGame(R"("coils": [ { "number": 9, "description": "Sling",
                                         "class": "lowPower", "fastFlipSwitch": 61 } ])")),
                    "Coil 9 (\"Sling\") uses switch 61 for fast flip, which is not in the "
                    "switches section."),
           "a fast-flip switch must be listed");
    expect(contains(errorsOf(withGame(R"("switches": [ { "number": 112, "description": "Button" } ],
             "coils": [ { "number": 29, "description": "P", "class": "highPower" },
                        { "number": 30, "description": "H", "class": "lowPower" } ],
             "flippers": [ { "name": "LR", "position": "lowerRight", "powerCoil": 29,
                             "holdCoil": 30 } ])")),
                    "switches[0] (\"Button\") has number 112, which the tool gives to the button "
                    "switch of flipper \"LR\""),
           "a listed switch on a flipper switch's number");
    expect(contains(errorsOf(withGame(
                        R"("diagrams": { "switches": { "flipperLeft": { "x": 0, "y": 1 } } })")),
                    "diagrams.switches has bad corners: corner flipperRight is missing."),
           "three corners are no outline");
    expect(contains(errorsOf(withGame(R"("diagrams": { "playfield": {} })")),
                    "diagrams has unknown key \"playfield\"."),
           "an unknown diagram");
    expect(contains(errorsOf(R"({ "game": { "title": "T", "platform": "Sys11" } })"),
                    "Platform \"Sys11\" has no direct-switch or flipper-button numbers defined."),
           "an unknown platform");

    const wizard::ParseResult skipped = wizard::parseDeviceData(
        withGame(R"("switches": [ { "number": 24, "description": "Always Closed" } ])"));
    expect(skipped.data && skipped.data->switches.empty() && skipped.data->skipped.size() == 1,
           "the always-closed switch is left out and said so");
}

void build()
{
    const std::string json = promptExample();
    const wizard::ParseResult parsed = wizard::parseDeviceData(json);
    expect(parsed.data.has_value(), "the example parses");
    wizard::BuildOptions options;
    options.sourceJson = json;
    const wizard::WizardBuild built = wizard::buildGame(*parsed.data, options);
    const model::Game& game = built.game;

    // The cabinet board for the knocker and the cabinet switches; one playfield board for the
    // coils (three of them could have borrowed the cabinet's spare outputs, but the slingshot
    // and the flipper still need a board); an Opto_16 for the trough; one board for the GI
    // string's connector alone.
    expect(built.counts.boards == 4 && game.ofKind(ComponentKind::Board).size() == 4,
           "four boards");
    expect(model::textField(game.ofKind(ComponentKind::Board)[0]->fields, "description") ==
               "Cabinet 1 (IO_16_8_1)",
           "the boards are named after their group");
    expect(game.ofKind(ComponentKind::Switch).size() == 9,
           "seven switches and the flipper's button and end-of-stroke switch");
    expect(game.ofKind(ComponentKind::Output).size() == 7, "seven outputs");
    expect(game.ofKind(ComponentKind::LedString).size() == 4,
           "lamps, flashers, GI and the cabinet");
    expect(game.ofKind(ComponentKind::Led).size() == 6,
           "three LEDs for the flasher, one each for the lamp, the GI and the cabinet");

    const Component& button = numbered(game, ComponentKind::Switch, 112);
    const Component& eos = numbered(game, ComponentKind::Switch, 111);
    const Component& power = numbered(game, ComponentKind::Output, 45);
    const Component& hold = numbered(game, ComponentKind::Output, 46);
    expect(model::textField(button.fields, "description") == "Lower Right Flipper Button" &&
               model::textField(button.fields, "debounceMode") == "fastFlip" &&
               button.fields.find("button") && button.fields.find("button")->toBool() == true,
           "the flipper button is a fast-flip button");
    expect(model::textField(eos.fields, "debounceMode") == "standard", "the EOS is standard");
    expect(&boardOf(game, button) == &boardOf(game, eos) &&
               &boardOf(game, button) == &boardOf(game, power) &&
               &boardOf(game, button) == &boardOf(game, hold),
           "the flipper's switches and windings share a board");
    expect(model::textField(power.fields, "fastFlipSwitch") == button.id &&
               model::intField(power.fields, "maxPulseTime") == 40 &&
               model::intField(power.fields, "power") == 255,
           "the power winding fires from the button, bounded at 40 ms");
    const Value* stops = power.fields.find("stopSwitches");
    expect(stops && stops->items().size() == 1 && stops->items()[0].text() == eos.id,
           "the end-of-stroke switch stops the power winding");
    expect(model::textField(hold.fields, "fastFlipSwitch") == button.id &&
               model::intField(hold.fields, "maxPulseTime") == 0 &&
               hold.fields.find("holdWinding") && !hold.fields.find("stopSwitches"),
           "the hold winding: a hold winding, unbounded, never stopped");

    const Component& sling = numbered(game, ComponentKind::Output, 9);
    const Component& slingSwitch = numbered(game, ComponentKind::Switch, 61);
    expect(model::textField(sling.fields, "fastFlipSwitch") == slingSwitch.id &&
               &boardOf(game, sling) == &boardOf(game, slingSwitch) &&
               model::intField(sling.fields, "minPulseTime") == 30 &&
               model::intField(sling.fields, "maxPulseTime") == 150,
           "the slingshot fires from its switch on its board, a 30 ms kick");
    expect(model::intField(sling.fields, "coolDownTime") == 100 &&
               !numbered(game, ComponentKind::Output, 45).fields.find("coolDownTime"),
           "the slingshot gets the board's 100 ms cool-down, the flipper none");
    const Component& motor = numbered(game, ComponentKind::Output, 20);
    expect(model::textField(motor.fields, "type") == "motor" &&
               model::intField(motor.fields, "power") == 64 &&
               model::intField(motor.fields, "maxPulseTime") == 0 &&
               motor.fields.find("ignoreGameOn"),
           "the motor: a quarter of the power, unbounded, runs without a game");
    const Component& trapDoor = numbered(game, ComponentKind::Output, 16);
    expect(trapDoor.fields.find("holdWinding") &&
               model::intField(trapDoor.fields, "maxPulseTime") == 0,
           "a hold winding of its own");
    const Component& release = numbered(game, ComponentKind::Output, 1);
    expect(model::intField(release.fields, "maxPulseTime") == 150 &&
               model::intField(release.fields, "minPulseTime") == 0 &&
               model::intField(release.fields, "power") == 255 &&
               model::intField(release.fields, "fastFlipSwitch", -1) == 0,
           "an ordinary coil's defaults");
    expect(release.fields.find("ignoreGameOn") && trapDoor.fields.find("ignoreGameOn") &&
               !sling.fields.find("ignoreGameOn") && !power.fields.find("ignoreGameOn") &&
               !hold.fields.find("ignoreGameOn"),
           "what the ROM fires itself works without a game; slings and flippers do not");
    const Component& knocker = numbered(game, ComponentKind::Output, 7);
    expect(model::textField(boardOf(game, knocker).fields, "description") ==
               "Cabinet 1 (IO_16_8_1)",
           "the backbox knocker rides on the cabinet board");
    const Component& service = numbered(game, ComponentKind::Switch, 5);
    expect(&boardOf(game, service) == &boardOf(game, knocker), "a direct switch in the cabinet");
    const Component& trough = numbered(game, ComponentKind::Switch, 31);
    expect(model::textField(boardOf(game, trough).fields, "type") == "Opto_16" &&
               model::intField(trough.fields, "port") == *model::gpioOfConnector("Opto_16", 1),
           "an opto in matrix column 3, row 1 is on the first input of an Opto_16");
    const Component& gunTrigger = numbered(game, ComponentKind::Switch, 11);
    const Value* position = gunTrigger.fields.find("playfield");
    expect(position && position->find("x")->text() == "0.5" &&
               position->find("y")->text() == "0.3",
           "a position is kept as the playfield field");

    const Component& lamp = numbered(game, ComponentKind::Led, 11);
    const Component* lampString = game.find(model::textField(lamp.fields, "string"));
    expect(model::textField(lamp.fields, "ledRole") == "lamp" && lampString &&
               model::textField(lampString->fields, "description") == "Lamps" &&
               lamp.fields.find("playfield"),
           "a playfield lamp on the Lamps string, with its position");
    const Component& flasher = numbered(game, ComponentKind::Led, 17);
    expect(model::textField(flasher.fields, "ledRole") == "flasher", "a flasher is an LED");
    const Component& gi = numbered(game, ComponentKind::Led, 1);
    expect(model::textField(gi.fields, "ledRole") == "gi", "GI is an LED");
    const Component& startLamp = numbered(game, ComponentKind::Led, 88);
    const Component* cabinet = game.find(model::textField(startLamp.fields, "string"));
    expect(cabinet && model::textField(cabinet->fields, "description") == "Cabinet" &&
               model::intField(cabinet->fields, "amount") == 1 &&
               model::textField(cabinet->fields, "ledType") == "GRB",
           "the cabinet lamp on the cabinet string");

    const Value fields = test::settingsOf(game);
    expect(model::textField(fields, "title") == "Dirty Harry", "the title");
    expect(model::textField(fields, "wizardSource") == json, "the source is kept");
    expect(model::textField(*model::fieldAt(fields, "ioBoards"), "platform") == "WPC" &&
               model::fieldAt(fields, "ini.Game.Rom")->text() == "dh_lx2",
           "the platform and the ROM");
    const std::optional<wizard::Corners> corners = wizard::locationCorners(game, "switches");
    expect(corners && near(corners->flipperLeft.x, 0.21) && near(corners->farRight.y, 0.08),
           "the switch page's corners are stored on the game");
    expect(wizard::locationCorners(game, "project/media/locations/switches.png").has_value(),
           "and found by the picture's path");
    expect(!wizard::locationCorners(game, "lamps"), "no corners for a page the JSON lacks");

    expect(built.heading == "Dirty Harry (WPC) will be created with:", "the preview's heading");
    expect(built.willCreate.size() == 4 && built.willCreate[0] == "4 I/O boards" &&
               built.willCreate[1] == "9 switches" && built.willCreate[2] == "7 PWM devices" &&
               built.willCreate[3] == "4 LED stripes",
           "what will be created");
    expect(built.flippers.size() == 1 && built.flippers[0].boards.size() == 1 &&
               built.flippers[0].buttonSwitch == 112,
           "the flipper table shows one board");
    bool gunNote = false;
    bool flipperNote = false;
    bool ledOnlyBoard = false;
    for (const std::string& note : built.notes) {
        gunNote = gunNote || contains(note, "\"Gun Motor\" (coil 20) is a motor");
        flipperNote = flipperNote || contains(note, "The 40 ms maximum pulse time");
        ledOnlyBoard = ledOnlyBoard || contains(note, "carries no switches or coils");
    }
    expect(gunNote && flipperNote && ledOnlyBoard, "the notes worth knowing");

    for (const validate::Issue& issue : validate::validate(game)) {
        expect(issue.severity != validate::Severity::Error,
               "the wizard's game validates: " + issue.message);
    }
    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    std::string issues;
    for (const std::string& issue : part.issues) {
        issues += issue + "\n";
    }
    expect(part.issues.empty(), "the generator has no issues:\n" + issues);
    const runtime::GeneratedFile* ioBoards = nullptr;
    for (const runtime::GeneratedFile& file : part.files) {
        if (file.path == runtime::kIoBoardsFile) {
            ioBoards = &file;
        }
    }
    expect(ioBoards != nullptr, "io-boards.yaml is generated");
    const io::YamlParseResult document = io::parseYaml(ioBoards->bytes);
    expect(document.error.empty() && document.document.find("pwmOutput") &&
               document.document.find("pwmOutput")->items().size() == 7,
           "io-boards.yaml has the outputs");
    expectLibppucAccepts(ioBoards->bytes, "the wizard's example game");
}

void optoColumns()
{
    // Two matrix columns of optos: each gets half an Opto_16, each switch the input of its row.
    std::string switches;
    for (const int number : {32, 31, 38, 41, 45}) {
        switches += std::string(switches.empty() ? "" : ", ") + "{ \"number\": " +
                    std::to_string(number) + ", \"description\": \"Opto " +
                    std::to_string(number) + "\", \"opto\": true }";
    }
    const wizard::ParseResult parsed =
        wizard::parseDeviceData(withGame("\"switches\": [" + switches + "]"));
    expect(parsed.data.has_value(), "optos parse");
    const wizard::Plan plan = wizard::allocateHardware(*parsed.data);
    for (const wizard::PlannedSwitch& entry : plan.switches) {
        const int row = entry.entry.number % 10;
        const int expected = entry.entry.number / 10 == 3 ? row : 8 + row;
        const wizard::PlannedBoard& board = plan.boards[static_cast<std::size_t>(entry.board - 1)];
        expect(entry.pin == expected && board.type ==
                                            "Opto_16",
               "opto " + std::to_string(entry.entry.number) + " on input " +
                   std::to_string(expected));
    }
}

// A device list from switch and coil entries, for the allocator.
wizard::DeviceData devicesOf(const std::vector<std::string>& switches,
                             const std::vector<std::string>& coils,
                             const std::vector<std::string>& flippers = {})
{
    auto list = [](const std::vector<std::string>& entries) {
        std::string text;
        for (const std::string& entry : entries) {
            text += (text.empty() ? "" : ", ") + entry;
        }
        return "[" + text + "]";
    };
    const wizard::ParseResult parsed = wizard::parseDeviceData(
        withGame("\"switches\": " + list(switches) + ", \"coils\": " + list(coils) +
                 ", \"flippers\": " + list(flippers)));
    std::string errors;
    for (const std::string& error : parsed.errors) {
        errors += error + "\n";
    }
    expect(parsed.data.has_value(), "the device list parses:\n" + errors);
    return *parsed.data;
}

std::string switchJson(int number)
{
    return "{ \"number\": " + std::to_string(number) + ", \"description\": \"Switch " +
           std::to_string(number) + "\" }";
}

std::string coilJson(int number, std::optional<int> fastFlip = std::nullopt,
                     const std::string& coilClass = "lowPower")
{
    return "{ \"number\": " + std::to_string(number) + ", \"description\": \"Coil " +
           std::to_string(number) + "\", \"class\": \"" + coilClass + "\"" +
           (fastFlip ? ", \"fastFlipSwitch\": " + std::to_string(*fastFlip) : std::string()) +
           " }";
}

int coilBoard(const wizard::Plan& plan, int number)
{
    for (const wizard::PlannedCoil& coil : plan.coils) {
        if (coil.entry.number == number) {
            return coil.board;
        }
    }
    test::fail("coil " + std::to_string(number) + " was not placed");
}

int switchBoard(const wizard::Plan& plan, int number)
{
    for (const wizard::PlannedSwitch& entry : plan.switches) {
        if (entry.entry.number == number) {
            return entry.board;
        }
    }
    test::fail("switch " + std::to_string(number) + " was not placed");
}

// config-tool's WizardHardwareAllocatorTest, on the same inputs.
void allocationParity()
{
    {
        // The coil first of twenty and its switch last of forty: plain packing would split them.
        std::vector<std::string> switches;
        for (int n = 11; n <= 49; ++n) {
            switches.push_back(switchJson(n));
        }
        switches.push_back(switchJson(61));
        std::vector<std::string> coils = {coilJson(9, 61)};
        for (int n = 100; n < 120; ++n) {
            coils.push_back(coilJson(n));
        }
        const wizard::Plan plan = wizard::allocateHardware(devicesOf(switches, coils));
        expect(coilBoard(plan, 9) == switchBoard(plan, 61),
               "a fast-flip pair survives a full machine");
    }
    {
        std::vector<std::string> switches;
        std::vector<std::string> coils;
        for (const int number : {63, 64, 65}) {
            switches.push_back(switchJson(number));
            coils.push_back(coilJson(number - 52, number));
        }
        for (int n = 100; n < 118; ++n) {
            coils.push_back(coilJson(n));
        }
        const wizard::Plan plan = wizard::allocateHardware(devicesOf(switches, coils));
        const std::set<int> boards = {coilBoard(plan, 11), coilBoard(plan, 12),
                                      coilBoard(plan, 13)};
        expect(boards.size() == 3, "three jet bumpers on three boards");
    }
    {
        std::vector<std::string> switches;
        std::vector<std::string> coils;
        int coil = 1;
        for (const int number : {61, 62, 63, 64, 65}) {
            switches.push_back(switchJson(number));
            coils.push_back(coilJson(coil++, number));
        }
        for (int n = 100; n < 111; ++n) {
            coils.push_back(coilJson(n));
        }
        const wizard::Plan plan = wizard::allocateHardware(devicesOf(switches, coils));
        expect(plan.boards.size() == 3,
               "sixteen coils need two boards, plus the cabinet's for its string");
    }
    {
        std::vector<std::string> coils;
        std::vector<std::string> flippers;
        for (const auto& [name, position, power, hold] :
             {std::tuple{"Lower Right", "lowerRight", 29, 30},
              std::tuple{"Lower Left", "lowerLeft", 31, 32},
              std::tuple{"Upper Right", "upperRight", 33, 34}}) {
            coils.push_back(coilJson(power, std::nullopt, "highPower"));
            coils.push_back(coilJson(hold));
            flippers.push_back(std::string("{ \"name\": \"") + name + "\", \"position\": \"" +
                               position + "\", \"powerCoil\": " + std::to_string(power) +
                               ", \"holdCoil\": " + std::to_string(hold) + " }");
        }
        for (int n = 100; n < 118; ++n) {
            coils.push_back(coilJson(n));
        }
        const wizard::Plan plan = wizard::allocateHardware(devicesOf({}, coils, flippers));
        const std::set<int> boards = {coilBoard(plan, 45), coilBoard(plan, 47),
                                      coilBoard(plan, 33)};
        expect(boards.size() == 3, "three flippers on three boards");
        expect(coilBoard(plan, 45) == coilBoard(plan, 46) &&
                   coilBoard(plan, 47) == coilBoard(plan, 48) &&
                   coilBoard(plan, 33) == coilBoard(plan, 34) &&
                   switchBoard(plan, 112) == coilBoard(plan, 45) &&
                   switchBoard(plan, 111) == coilBoard(plan, 45),
               "each flipper's windings, button and end-of-stroke switch stay together");
    }
}

void positionsAndPages()
{
    // A skewed scan on its side: the flipper end on the right of the image.
    const wizard::Corners corners = {{0.9, 0.2}, {0.92, 0.85}, {0.1, 0.9}, {0.12, 0.15}};
    const wizard::Point origin = wizard::playfieldToImage(corners, {0.0, 0.0});
    const wizard::Point far = wizard::playfieldToImage(corners, {1.0, 1.0});
    expect(near(origin.x, 0.9) && near(origin.y, 0.2) && near(far.x, 0.1) && near(far.y, 0.9),
           "the corners map to themselves");
    for (const wizard::Point point : {wizard::Point{0.36, 0.88}, wizard::Point{0.5, 0.3},
                                      wizard::Point{0.0, 1.0}, wizard::Point{0.97, 0.02}}) {
        const std::optional<wizard::Point> back =
            wizard::imageToPlayfield(corners, wizard::playfieldToImage(corners, point));
        expect(back && std::abs(back->x - point.x) < 1e-9 && std::abs(back->y - point.y) < 1e-9,
               "image to playfield inverts playfield to image");
    }
    const wizard::Point upright = wizard::playfieldToImage(wizard::uprightCorners(), {0.25, 0.75});
    expect(near(upright.x, 0.25) && near(upright.y, 0.25),
           "on an upright picture of the playfield, y counts from the bottom");
    const wizard::Corners line = {{0.1, 0.1}, {0.2, 0.2}, {0.3, 0.3}, {0.4, 0.4}};
    expect(!wizard::imageToPlayfield(line, {0.5, 0.1}), "corners in a line resolve nothing");

    test::TemporaryFolder folder;
    const std::filesystem::path picture = folder.path() / "Switch Page.png";
    std::ofstream(picture, std::ios::binary) << "not really a png";
    const std::filesystem::path lamps = folder.path() / "lamps.jpg";
    std::ofstream(lamps, std::ios::binary) << "not really a jpeg";
    const wizard::ParseResult parsed = wizard::parseDeviceData(promptExample());
    wizard::BuildOptions options;
    options.locationPages["switches"] = picture;
    options.locationPages["lamps"] = lamps;
    options.locationPages["coils"] = folder.path() / "solenoids.pdf";
    const wizard::WizardBuild built = wizard::buildGame(*parsed.data, options);
    const std::vector<model::Asset>& assets = built.game.assets();
    expect(assets.size() == 2 && assets[0].path == "project/media/locations/switches.png" &&
               assets[0].sourceFile == picture &&
               assets[1].path == "project/media/locations/lamps.jpg",
           "the location pages are the project's media, named as the content import names them");
    bool withCorners = false;
    bool withoutCorners = false;
    for (const std::string& line : built.willCreate) {
        withCorners =
            withCorners || line == "the Switch Locations image, with its playfield corners";
        withoutCorners =
            withoutCorners || line == "the Lamp Locations image, without its playfield corners";
    }
    expect(withCorners && withoutCorners, "the preview says which page has its corners");
    bool refused = false;
    for (const std::string& note : built.notes) {
        refused = refused || contains(note, "solenoids.pdf is not a png");
    }
    expect(refused, "a page that is not a picture is said to be left out");
}


// Road Show (gaps found making its project): an upper left flipper on WPC's upper right channel,
// coils the ROM holds, a motor of a known voltage, and what WPC fixes for every machine.
void roadShow()
{
    const wizard::ParseResult parsed = wizard::parseDeviceData(withGame(R"(
        "switches": [ { "number": 22, "description": "Coin Door Closed", "location": "cabinet" } ],
        "coils": [
          { "number": 4, "description": "Right Ramp Diverter", "class": "lowPower", "held": true },
          { "number": 23, "description": "Bulldozer Motor", "class": "lowPower", "type": "motor",
            "voltage": 12 },
          { "number": 28, "description": "Shaker Motor", "class": "lowPower", "type": "motor" },
          { "number": 33, "description": "Upper Left Flipper Power", "class": "highPower" },
          { "number": 34, "description": "Upper Left Flipper Hold", "class": "lowPower" },
          { "number": 35, "description": "Middle Left Flipper Power", "class": "highPower" },
          { "number": 36, "description": "Middle Left Flipper Hold", "class": "lowPower" } ],
        "flippers": [
          { "name": "Upper Left", "position": "upperLeft", "powerCoil": 33, "holdCoil": 34 },
          { "name": "Middle Left", "powerCoil": 35, "holdCoil": 36 } ])"));
    expect(parsed.data.has_value(), "Road Show's devices parse");
    if (!parsed.data) {
        return;
    }
    const wizard::WizardBuild built = wizard::buildGame(*parsed.data, {});
    const model::Game& game = built.game;
    expect(model::textField(numbered(game, ComponentKind::Switch, 116).fields, "description") ==
                   "Upper Left Flipper Button" &&
               model::textField(numbered(game, ComponentKind::Switch, 118).fields,
                                "description") == "Middle Left Flipper Button",
           "a flipper gets its channel's button from its coils and keeps its own name");
    const Component& diverter = numbered(game, ComponentKind::Output, 4);
    expect(model::intField(diverter.fields, "holdPowerActivationTime") == 50 &&
               model::intField(diverter.fields, "holdPower") == 64 &&
               model::intField(diverter.fields, "maxPulseTime") == 2000,
           "a held coil: a cautious kick, a quarter after it, bounded at two seconds");
    expect(model::intField(numbered(game, ComponentKind::Output, 23).fields, "power") == 64 &&
               model::intField(numbered(game, ComponentKind::Output, 28).fields, "power") == 64,
           "a motor's power follows its voltage, and is a quarter without one");
    const Value& fields = game.game().fields;
    const Value* gameOn = model::fieldAt(fields, "ioBoards.gameOnSolenoid");
    const Value* coinDoor = model::fieldAt(fields, "ioBoards.coinDoorClosedSwitch");
    const Value* boardFlippers = model::fieldAt(fields, "ioBoards.boardFlippers");
    expect(gameOn && gameOn->toInteger() == 31 && coinDoor && coinDoor->toInteger() == 22 &&
               boardFlippers && boardFlippers->toBool(),
           "WPC's game-on solenoid, coin door switch and board flippers");

    expect(contains(errorsOf(withGame(R"(
        "coils": [ { "number": 33, "description": "P", "class": "highPower" },
                   { "number": 34, "description": "H", "class": "lowPower" } ],
        "flippers": [ { "name": "A", "powerCoil": 33, "holdCoil": 34 },
                      { "name": "B", "powerCoil": 33, "holdCoil": 34 } ])")),
                    "is on the same flipper channel as \"A\""),
           "two flippers on one channel");

    // The 8-driver board's flashers: the manual's 37-44, PinMAME's 51-58. Each is a few LEDs.
    const wizard::ParseResult aux = wizard::parseDeviceData(withGame(R"(
        "coils": [ { "number": 39, "description": "Aux Coil", "class": "lowPower" } ],
        "flashers": [ { "number": 37, "description": "Red's Mouth", "leds": 5 },
                      { "number": 38, "description": "Ted's Mouth" },
                      { "number": 17, "description": "Ramp Flasher" } ])"));
    expect(aux.data.has_value(), "aux flashers parse");
    if (!aux.data) {
        return;
    }
    expect(aux.data->flashers[0].number == 51 && aux.data->flashers[1].number == 52 &&
               aux.data->flashers[2].number == 17 && aux.data->coils[0].number == 53,
           "the 8-driver board's outputs move to PinMAME's numbers, the others stay");
    const model::Game auxGame = wizard::buildGame(*aux.data, {}).game;
    std::map<int64_t, std::vector<const Component*>> byNumber;
    for (const Component* led : auxGame.ofKind(ComponentKind::Led)) {
        byNumber[model::intField(led->fields, "number")].push_back(led);
    }
    expect(byNumber[51].size() == 5 && byNumber[52].size() == 3 && byNumber[17].size() == 3,
           "a flasher gets the LEDs it asks for, 3 without");
    std::vector<int64_t> places;
    for (const Component* led : byNumber[51]) {
        places.push_back(model::intField(led->fields, "ledNumber"));
    }
    std::sort(places.begin(), places.end());
    expect(places.back() - places.front() == 4 &&
               model::textField(byNumber[51].front()->fields, "description") == "Red's Mouth 1",
           "a flasher's LEDs sit together in the string, numbered in their description");
    // WPC-95 has no 8-driver board: 37-40 are the driver board's own, PinMAME's 41-44.
    const wizard::ParseResult wpc95 = wizard::parseDeviceData(
        R"({ "game": { "title": "T", "platform": "WPC-95" },
             "coils": [ { "number": 37, "description": "LED Clock", "class": "genPurpose" },
                        { "number": 31, "description": "P", "class": "highPower" },
                        { "number": 32, "description": "H", "class": "lowPower" } ],
             "flippers": [ { "name": "Lower Left", "powerCoil": 31, "holdCoil": 32 } ],
             "flashers": [ { "number": 39, "description": "Strobe" } ] })");
    expect(wpc95.data && wpc95.data->coils[0].number == 41 && wpc95.data->coils[1].number == 47 &&
               wpc95.data->flashers[0].number == 43 && wpc95.data->game.platform == "WPC",
           "WPC-95's outputs 37-40 become 41-44, and the project's platform is WPC");
    expect(contains(errorsOf(withGame(
                        R"("flashers": [ { "number": 17, "description": "F", "leds": 0 } ])")),
                    "flashers[0] (\"F\") has \"leds\" that is no whole number from 1 to 16."),
           "a flasher with no LEDs");
    expect(contains(errorsOf(withGame(R"("flashers": [ { "number": 37, "description": "A" },
                                                         { "number": 51, "description": "B" } ])")),
                    "37 (\"A\") is on the auxiliary driver board, which PinMAME drives as 51, "
                    "and \"B\" already uses 51."),
           "an aux output on a number already in use");
    expect(contains(errorsOf(withGame(
                        R"("lamps": [ { "number": 11, "description": "L", "leds": 2 } ])")),
                    "unknown key \"leds\""),
           "only a flasher has leds");
}
} // namespace

void runWizardTests()
{
    prompt();
    parser();
    build();
    roadShow();
    optoColumns();
    allocationParity();
    positionsAndPages();
    std::cout << "checked: the new game wizard\n";
}
