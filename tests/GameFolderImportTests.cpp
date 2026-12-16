#include "TestSupport.h"
#include "edit/VariantImport.h"
#include "io/Yaml.h"
#include "model/Schema.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

model::Game importMinimal()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    return std::move(*imported.game);
}

Component* switchNumbered(model::Game& game, int64_t number)
{
    for (Component& component : game.components()) {
        if (component.kind == ComponentKind::Switch &&
            model::intField(component.fields, "number") == number) {
            return &component;
        }
    }
    return nullptr;
}

const Value& outputNumbered(const Value& document, int64_t number)
{
    for (const Value& output : document.find("pwmOutput")->items()) {
        if (model::intField(output, "number") == number) {
            return output;
        }
    }
    test::fail("no output " + std::to_string(number));
}

void testImportMakesComponentsAndAssets()
{
    const model::Game game = importMinimal();
    expect(game.ofKind(ComponentKind::Board).size() == 3, "three boards");
    expect(game.ofKind(ComponentKind::Switch).size() == 5, "five switches");
    expect(game.ofKind(ComponentKind::Output).size() == 2, "two outputs");
    expect(game.ofKind(ComponentKind::LedString).size() == 1, "one LED string");
    expect(game.ofKind(ComponentKind::Led).size() == 1, "one LED, a component of its own");
    expect(model::textField(game.ofKind(ComponentKind::Led).front()->fields, "ledRole") == "lamp",
           "in its string's lamps");
    expect(game.ofKind(ComponentKind::Rule).size() == 1, "one rule");

    const Component* rule = game.ofKind(ComponentKind::Rule).front();
    expect(model::textField(rule->fields, "title") == "attract", "the rule's title");
    expect(model::intField(rule->fields, "weight") == 10, "the rule's weight");
    expect(rule->attachments.at("lua").find("onSwitchChanged") != std::string::npos,
           "the rule's Lua");

    bool translite = false;
    bool rom = false;
    const model::Game resolved = runtime::resolveDefault(game);
    for (const model::Asset& asset : resolved.assets()) {
        expect(asset.path.rfind("state/", 0) != 0, "a machine's state is not imported");
        translite = translite || asset.path == "translite-on.png";
        rom = rom || asset.path == "pinmame/roms/minimal.zip";
    }
    expect(translite && rom, "the translite and the ROM are assets");

    const Value gameYaml = *test::settingsOf(game).find(runtime::kGameGameYaml);
    expect(gameYaml.find("tilt") && gameYaml.find("ballSave") && gameYaml.find("kit"),
           "tilt moved from io-boards.yaml to game.yaml, beside what game.yaml had");
}

void testReferencesAreIds()
{
    model::Game game = importMinimal();
    const Component* button = switchNumbered(game, 112);
    const Component* eos = switchNumbered(game, 111);
    for (const Component* output : game.ofKind(ComponentKind::Output)) {
        if (model::intField(output->fields, "number") == 45) {
            expect(output->fields.find("fastFlipSwitch")->text() == button->id,
                   "fastFlipSwitch names the button's ID");
            expect(output->fields.find("stopSwitches")->items()[0].text() == eos->id,
                   "stopSwitches names the EOS's ID");
        } else {
            expect(output->fields.find("fastFlipSwitch")->text() == "0",
                   "fastFlipSwitch 0 names no switch and stays a number");
        }
    }
}

void testGeneratedMatchesTheFolder()
{
    const model::Game game = importMinimal();
    std::vector<std::string> issues;
    const Value generated = runtime::ioBoardsDocument(game, &issues);
    expect(issues.empty(), "no issues for the minimal game");

    io::YamlParseResult original =
        io::readYamlFile(test::fixture("minimal-game") / runtime::kIoBoardsFile);
    original.document.remove("tilt");
    std::string where;
    expect(test::sameDocument(generated, original.document, &where),
           "io-boards.yaml comes back as it was, without the game block: " + where);
}

void testRenumberingFollowsReferences()
{
    model::Game game = importMinimal();
    switchNumbered(game, 112)->fields.set("number", Value::integer(114));
    const Value generated = runtime::ioBoardsDocument(game);
    expect(model::intField(outputNumbered(generated, 45), "fastFlipSwitch") == 114,
           "the flipper follows its renumbered button");
}

void testDisabledAndDerived()
{
    model::Game game = importMinimal();
    // A device that is not enabled stays in the project and out of the runtime files, and so
    // does everything on a board that is not enabled.
    switchNumbered(game, 13)->fields.set("enabled", Value::boolean(false));
    for (Component& component : game.components()) {
        if (component.kind == ComponentKind::Board) {
            component.fields.remove("pollEvents");
            if (model::intField(component.fields, "number") == 1) {
                component.fields.set("notes", Value::string("in the cabinet"));
            }
        }
    }
    const Value generated = runtime::ioBoardsDocument(game);
    for (const Value& entry : generated.find("switches")->items()) {
        expect(model::intField(entry, "number") != 13, "a disabled switch is not written");
    }
    for (const Value& board : generated.find("boards")->items()) {
        expect(board.find("pollEvents") != nullptr, "pollEvents is derived when not set");
        expect(board.find("notes") == nullptr, "authoring keys are not written");
    }

    for (Component& component : game.components()) {
        if (component.kind == ComponentKind::Board && model::intField(component.fields, "number") == 2) {
            component.fields.set("enabled", Value::boolean(false));
        }
    }
    const Value withoutPlayfield = runtime::ioBoardsDocument(game);
    expect(withoutPlayfield.find("boards")->items().size() == 2, "the disabled board is gone");
    for (const Value& output : withoutPlayfield.find("pwmOutput")->items()) {
        expect(model::intField(output, "board") != 2, "and its outputs with it");
    }
}

void testRuntimePart()
{
    model::Game game = importMinimal();
    runtime::RuntimePart part = runtime::generateRuntimePart(game);
    bool rule = false;
    bool gameYaml = false;
    for (const runtime::GeneratedFile& file : part.files) {
        rule = rule || file.path == "rules/0010-attract.lua";
        gameYaml = gameYaml || file.path == runtime::kGameFile;
    }
    expect(rule && gameYaml, "the rule keeps its file name, and game.yaml is written");

    for (Component& component : game.components()) {
        if (component.kind == ComponentKind::Rule) {
            component.fields.set("enabled", Value::boolean(false));
        }
    }
    part = runtime::generateRuntimePart(game);
    for (const runtime::GeneratedFile& file : part.files) {
        expect(file.path.rfind("rules/", 0) != 0, "a disabled rule is not written");
    }
}

// A wiring with everything that becomes components below a board: a switch matrix, a lamp
// matrix, DIP switches, an LED string with lamps, GI and an effect, an output with an effect.
const char* kNestedWiring = R"YAML(
ppucVersion: 1
rom: dummy
serialPort: dummy
platform: WPC
coinDoorClosedSwitch: 22
gameOnSolenoid: 31
debug: false
boards:
  - { description: 'Matrix board', number: 3, pollEvents: true, type: IO_16x8_matrix }
  - { description: 'Lamp board', number: 4, pollEvents: false, type: Out_8x10 }
dipSwitches:
  - { description: 'Free play', number: 1, on: false }
switches: []
ledStripes:
  - description: 'Inserts'
    board: 4
    port: 29
    ledType: GRBW
    brightness: 100
    amount: 4
    lightUp: 2
    afterGlow: 3
    segments: [{ number: 1, from: 2, to: 3 }]
    lamps:
      - { description: 'Lamp A', number: 11, ledNumber: 0, color: 00FF0000 }
      - { description: 'Lamp B', number: 12, ledNumber: 1, color: 0000FF00 }
    flashers: []
    gi:
      - { description: 'GI 1', number: 1, ledNumber: 2, color: FF000000 }
    effects:
      - { name: attract, description: 'Attract', colors: [FF000000], duration: 0, effect: 11, reverse: 0, segment: 1, speed: 1000, mode: 0, priority: 1, repeat: 0 }
pwmOutput:
  - description: 'Flasher'
    type: flasher
    number: 17
    board: 3
    port: 27
    power: 128
    holdPower: 0
    holdPowerActivationTime: 0
    minPulseTime: 0
    maxPulseTime: 0
    fastFlipSwitch: 0
    effects:
      - { name: pulse, description: 'Pulse', duration: 500, effect: 1, frequency: 2, maxIntensity: 255, minIntensity: 0, mode: 0, priority: 1, repeat: -1 }
mechs: {  }
switchMatrix:
  description: 'Playfield matrix'
  board: 3
  activeLow: false
  rows: 8
  switches:
    - { description: 'Left Outlane', number: 26, board: 3, port: 9 }
    - { description: 'Right Outlane', number: 27, board: 3, port: 10, button: false }
lampMatrix:
  description: 'Lamps'
  board: 4
  rows: 8
  lamps:
    - { description: 'Special', number: 31, port: 0 }
)YAML";

const char* kNestedGame = R"YAML(
kit: true
tilt:
  switches: [26, 99]
  warnings: 1
ballSave:
  enabled: true
  drainSwitches: [27]
  kickCoil: 17
  lamp: 11
)YAML";

model::Game importNested()
{
    runtime::FolderSource source;
    source.files = {runtime::kIoBoardsFile, runtime::kGameFile};
    source.read = [](const std::string& name) -> std::optional<std::string> {
        if (name == runtime::kIoBoardsFile) {
            return std::string(kNestedWiring);
        }
        if (name == runtime::kGameFile) {
            return std::string(kNestedGame);
        }
        return std::nullopt;
    };
    source.asset = [](const std::string& name) { return model::Asset{name, {}, {}, {}, {}}; };
    runtime::ImportResult imported = runtime::importGameFolder(source);
    expect(imported.game.has_value(), "the nested wiring imports");
    return std::move(*imported.game);
}

Component* firstOfKind(model::Game& game, ComponentKind kind, int64_t number)
{
    for (Component& component : game.components()) {
        if (component.kind == kind && model::intField(component.fields, "number") == number) {
            return &component;
        }
    }
    test::fail("no " + std::string(model::kindName(kind)) + " " + std::to_string(number));
}

void testNestedRoundTrip()
{
    model::Game game = importNested();
    expect(game.ofKind(ComponentKind::MatrixSwitch).size() == 2, "two matrix switches");
    expect(game.ofKind(ComponentKind::MatrixLamp).size() == 1, "one matrix lamp");
    expect(game.ofKind(ComponentKind::DipSwitch).size() == 1, "one DIP switch");
    std::size_t leds = 0;
    std::size_t segmentLeds = 0;
    for (const Component* led : game.ofKind(ComponentKind::Led)) {
        (model::textField(led->fields, "ledRole") == "segment" ? segmentLeds : leds) += 1;
    }
    expect(leds == 3, "three LEDs");
    expect(segmentLeds > 0, "and the segment LEDs of the string's segments");
    expect(game.ofKind(ComponentKind::LedEffect).size() == 1, "one LED effect");
    expect(game.ofKind(ComponentKind::PwmEffect).size() == 1, "one PWM effect");
    expect(firstOfKind(game, ComponentKind::MatrixSwitch, 26)->fields.find("board")->isNull(),
           "a matrix switch's board is the matrix's to say");

    std::vector<std::string> issues;
    const Value generated = runtime::ioBoardsDocument(game, &issues);
    const io::YamlParseResult original = io::parseYaml(kNestedWiring);
    std::string where;
    expect(test::sameDocument(generated, original.document, &where),
           "the nested wiring comes back as it was: " + where);
    expect(issues.empty(), "without issues");

    // A matrix switch's opto is the project's: none imported, and set, the wiring is the same.
    Component* opto = firstOfKind(game, ComponentKind::MatrixSwitch, 26);
    expect(opto->fields.find("opto") == nullptr, "an imported matrix switch is no opto");
    expect(model::isAuthoringKey(ComponentKind::MatrixSwitch, "opto"), "opto is an authoring field");
    opto->fields.set("opto", Value::boolean(true));
    expect(test::sameDocument(runtime::ioBoardsDocument(game), original.document, &where),
           "an opto is not written to the game folder: " + where);
    opto->fields.remove("opto");

    // Moving the matrix to another board moves its switches with it.
    Component* board = firstOfKind(game, ComponentKind::Board, 3);
    board->fields.set("number", Value::integer(5));
    const Value moved = runtime::ioBoardsDocument(game);
    for (const Value& entry : moved.find("switchMatrix")->find("switches")->items()) {
        expect(model::intField(entry, "board") == 5, "the matrix switches follow their board");
    }

    // A disabled LED is left out of its string, and a disabled string with all of its LEDs.
    firstOfKind(game, ComponentKind::Led, 12)->fields.set("enabled", Value::boolean(false));
    const Value withoutLamp = runtime::ioBoardsDocument(game);
    expect(withoutLamp.find("ledStripes")->items()[0].find("lamps")->items().size() == 1,
           "the disabled LED is not written");
}

void testGameBlockReferences()
{
    model::Game game = importNested();
    const Value gameYaml = *test::settingsOf(game).find(runtime::kGameGameYaml);
    const Component* outlane = firstOfKind(game, ComponentKind::MatrixSwitch, 26);
    expect(gameYaml.find("tilt")->find("switches")->items()[0].text() == outlane->id,
           "tilt.switches names the matrix switch's ID");
    expect(gameYaml.find("tilt")->find("switches")->items()[1].text() == "99" &&
               !gameYaml.find("tilt")->find("switches")->items()[1].isString(),
           "a number nothing in the project has stays a number");
    expect(gameYaml.find("ballSave")->find("kickCoil")->text() ==
               firstOfKind(game, ComponentKind::Output, 17)->id,
           "kickCoil names the output's ID");
    expect(gameYaml.find("ballSave")->find("lamp")->text() == "11",
           "a lamp stays a number");

    firstOfKind(game, ComponentKind::MatrixSwitch, 27)->fields.set("number", Value::integer(28));
    runtime::RuntimePart part = runtime::generateRuntimePart(game);
    std::optional<std::string> written;
    for (const runtime::GeneratedFile& file : part.files) {
        if (file.path == runtime::kGameFile) {
            written = file.bytes;
        }
    }
    expect(written.has_value(), "game.yaml is written");
    const io::YamlParseResult parsed = io::parseYaml(*written);
    expect(parsed.document.find("ballSave")->find("drainSwitches")->items()[0].text() == "28",
           "the renumbered drain switch is written with its new number");
    expect(parsed.document.find("kit") != nullptr, "keys the tool does not know are kept");

    firstOfKind(game, ComponentKind::MatrixSwitch, 26)->fields.set("enabled", Value::boolean(false));
    part = runtime::generateRuntimePart(game);
    bool reported = false;
    for (const std::string& issue : part.issues) {
        reported = reported || issue.find("tilt.switches") != std::string::npos;
    }
    expect(reported, "a reference to a disabled switch is reported");
}


// PHP's YAML writes an empty list as "{  }": config-tool's exports and Trinity's io-boards.yaml
// have it so. It is imported as the empty list it is.
model::Game importWiring(const std::string& wiring)
{
    runtime::FolderSource source;
    source.files = {runtime::kIoBoardsFile};
    source.read = [wiring](const std::string& name) -> std::optional<std::string> {
        if (name == runtime::kIoBoardsFile) {
            return wiring;
        }
        return std::nullopt;
    };
    source.asset = [](const std::string& name) { return model::Asset{name, {}, {}, {}, {}}; };
    runtime::ImportResult imported = runtime::importGameFolder(source);
    expect(imported.game.has_value(), "the wiring imports");
    return std::move(*imported.game);
}

void testEmptyMapsAreEmptyLists()
{
    const std::string wiring = R"YAML(
ppucVersion: 1
rom: dummy
platform: WPC
boards:
  - { description: 'Board', number: 0, pollEvents: true }
dipSwitches: {  }
switches: []
ledStripes:
  - { description: 'GI', board: 0, port: 29, ledType: WS2812, amount: 1, lamps: {  }, gi: {  }, effects: {  }, segments: {  } }
pwmOutput:
  - { description: 'Coil', number: 1, board: 0, port: 24, type: coil, effects: {  } }
)YAML";
    std::string lists = wiring;
    for (std::size_t at = lists.find("{  }"); at != std::string::npos; at = lists.find("{  }")) {
        lists.replace(at, 4, "[]");
    }
    const model::Game braces = importWiring(wiring);
    const model::Game brackets = importWiring(lists);

    const Value generated = runtime::ioBoardsDocument(braces);
    expect(generated.find("dipSwitches")->isList(), "dipSwitches is a list");
    const Value& string = generated.find("ledStripes")->items()[0];
    for (const char* key : {"lamps", "gi", "effects", "segments"}) {
        expect(string.find(key) && string.find(key)->isList(),
               std::string("the LED string's ") + key + " is a list");
    }
    expect(generated.find("pwmOutput")->items()[0].find("effects")->isList(),
           "the output's effects is a list");
    expect(edit::compareMachines(braces, brackets).empty(),
           "the two spellings are the same machine");
}

} // namespace

void runGameFolderImportTests()
{
    testImportMakesComponentsAndAssets();
    testReferencesAreIds();
    testGeneratedMatchesTheFolder();
    testRenumberingFollowsReferences();
    testDisabledAndDerived();
    testRuntimePart();
    testNestedRoundTrip();
    testGameBlockReferences();
    testEmptyMapsAreEmptyLists();
}
