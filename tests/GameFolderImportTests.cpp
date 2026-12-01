#include "TestSupport.h"
#include "io/Yaml.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"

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
    expect(game.ofKind(ComponentKind::Rule).size() == 1, "one rule");

    const Component* rule = game.ofKind(ComponentKind::Rule).front();
    expect(model::textField(rule->fields, "title") == "attract", "the rule's title");
    expect(model::intField(rule->fields, "weight") == 10, "the rule's weight");
    expect(rule->attachments.at("lua").find("onSwitchChanged") != std::string::npos,
           "the rule's Lua");

    bool translite = false;
    bool rom = false;
    for (const model::Asset& asset : game.assets()) {
        expect(asset.path.rfind("state/", 0) != 0, "a machine's state is not imported");
        translite = translite || asset.path == "translite-on.png";
        rom = rom || asset.path == "pinmame/roms/minimal.zip";
    }
    expect(translite && rom, "the translite and the ROM are assets");

    const Value& gameYaml = *game.game().fields.find(runtime::kGameGameYaml);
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
                component.fields.set("role", Value::string("cabinet"));
            }
        }
    }
    const Value generated = runtime::ioBoardsDocument(game);
    for (const Value& entry : generated.find("switches")->items()) {
        expect(model::intField(entry, "number") != 13, "a disabled switch is not written");
    }
    for (const Value& board : generated.find("boards")->items()) {
        expect(board.find("pollEvents") != nullptr, "pollEvents is derived when not set");
        expect(board.find("role") == nullptr, "authoring keys are not written");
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

} // namespace

void runGameFolderImportTests()
{
    testImportMakesComponentsAndAssets();
    testReferencesAreIds();
    testGeneratedMatchesTheFolder();
    testRenumberingFollowsReferences();
    testDisabledAndDerived();
    testRuntimePart();
}
