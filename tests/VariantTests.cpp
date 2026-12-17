// One machine, several games (runtime/Variants.h, docs/VARIANTS.md).

#include <cstdlib>
#include <fstream>
#include <iostream>

#include "TestSupport.h"

#include "edit/History.h"
#include "edit/VariantImport.h"
#include "io/Yaml.h"
#include "model/IniPages.h"
#include "model/Schema.h"
#include "project/ProjectFile.h"
#include "project/VariantExport.h"
#include "runtime/Library.h"
#include "runtime/Packs.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Scoreboard.h"
#include "runtime/Variants.h"
#include "validate/Validation.h"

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

std::string fileOf(const runtime::RuntimePart& part, const std::string& path)
{
    for (const runtime::GeneratedFile& file : part.files) {
        if (file.path == path) {
            return file.bytes;
        }
    }
    return {};
}

void apply(model::Game& game, edit::Command command)
{
    edit::History history;
    history.apply(game, std::move(command));
}

// An import is the machine and one variant: the game's settings moved, the machine's stayed.
void testImportIsOneVariant()
{
    const model::Game game = importMinimal();
    const std::vector<const Component*> variants = runtime::variants(game);
    expect(variants.size() == 1, "one variant");
    const Component& variant = *variants.front();
    expect(runtime::variantRom(variant) == "minimal" && runtime::variantEngine(variant) == "pinmame",
           "the original ROM's: its ROM and engine");
    expect(variant.fields.find(runtime::kGameGameYaml)->find("tilt") != nullptr,
           "game.yaml is the variant's");
    const Value& machine = game.game().fields;
    expect(!machine.find(runtime::kGameGameYaml) && !model::fieldAt(machine, "ini.Game.Rom"),
           "and no longer the machine's");
    expect(model::fieldAt(machine, "ini.Runtime.BallSearch") != nullptr,
           "the machine keeps its own ppuc.ini keys");
    expect(runtime::isVariantIniKey("Game", "Rom") && runtime::isVariantIniKey("Menu", "Title") &&
               runtime::isVariantIniKey("Runtime", "PUP") &&
               !runtime::isVariantIniKey("Paths", "Serial") &&
               !runtime::isVariantIniKey("Runtime", "SwitchReplyDelayUs"),
           "a game's keys and the machine's");
}

// Two variants: each game folder is the machine with that variant's settings, DIP switches and
// rules.
void testTwoVariants()
{
    model::Game game = importMinimal();
    const std::string original = runtime::variants(game).front()->id;

    std::string custom;
    apply(game, edit::addComponent(game, ComponentKind::Variant, game.game().id, &custom));
    expect(!custom.empty() && runtime::variants(game).size() == 2, "a second variant");
    expect(runtime::variantEngine(*game.find(custom)) == "script", "a new variant is a custom game");
    apply(game, edit::setField(game, custom, "gameYaml.emGame.ballsPerGame", Value::integer(5)));
    apply(game, edit::setField(game, custom, "ini.Menu.Title", Value::string("Trinity")));

    // A DIP switch of the original's, a rule of the custom game's only.
    std::string dip;
    apply(game, edit::addComponent(game, ComponentKind::DipSwitch, original, &dip));
    expect(model::textField(game.find(dip)->fields, "variant") == original,
           "a DIP switch belongs to its variant");
    std::string rule;
    apply(game, edit::addComponent(game, ComponentKind::Rule, game.game().id, &rule));
    Value only = Value::list();
    only.push(Value::string(custom));
    apply(game, edit::setField(game, rule, "variants", only));
    apply(game, edit::setAttachment(game, rule, "lua", "-- the custom game's rule\n"));

    const runtime::RuntimePart first = runtime::generateRuntimePart(game);
    const runtime::RuntimePart second =
        runtime::generateRuntimePart(runtime::resolveVariant(game, custom));

    const std::string firstIni = fileOf(first, runtime::kIniFile);
    const std::string secondIni = fileOf(second, runtime::kIniFile);
    expect(firstIni.find("Engine=pinmame") != std::string::npos &&
               firstIni.find("BallSearch=false") != std::string::npos,
           "the original runs the ROM, with the machine's settings");
    expect(secondIni.find("Engine=script") != std::string::npos &&
               secondIni.find("Title=Trinity") != std::string::npos &&
               secondIni.find("BallSearch=false") != std::string::npos &&
               secondIni.find("Rom=minimal") == std::string::npos,
           "the custom game runs the script engine, its card, the machine's settings, no ROM");
    expect(fileOf(second, runtime::kGameFile).find("ballsPerGame: 5") != std::string::npos &&
               fileOf(first, runtime::kGameFile).find("ballsPerGame") == std::string::npos,
           "each has its own game.yaml");

    const io::YamlParseResult firstBoards = io::parseYaml(fileOf(first, runtime::kIoBoardsFile));
    const io::YamlParseResult secondBoards = io::parseYaml(fileOf(second, runtime::kIoBoardsFile));
    const Value* firstDips = firstBoards.document.find("dipSwitches");
    const Value* secondDips = secondBoards.document.find("dipSwitches");
    expect(firstDips && firstDips->isList() && firstDips->items().size() == 1 &&
               !firstDips->items().front().find("variant"),
           "the original has its DIP switch, without the variant");
    expect(!secondDips || !secondDips->isList() || secondDips->items().empty(),
           "the custom game has none");
    std::string where;
    Value firstSwitches = *firstBoards.document.find("switches");
    expect(test::sameDocument(firstSwitches, *secondBoards.document.find("switches"), &where),
           "both have the machine's switches: " + where);

    auto hasRule = [&](const runtime::RuntimePart& part) {
        for (const runtime::GeneratedFile& file : part.files) {
            if (file.path.rfind(runtime::kRulesFolder + std::string("/"), 0) == 0 &&
                file.path.find("new-rule") != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    expect(hasRule(second) && !hasRule(first), "the rule is the custom game's only");

    // A game rule in all variants runs only where the script engine does.
    std::string gameRule;
    apply(game, edit::addComponent(game, ComponentKind::Rule, game.game().id, &gameRule));
    expect(runtime::ruleRole(*game.find(gameRule)) == runtime::kRuleEffect,
           "a new rule is an effect");
    apply(game, edit::setField(game, gameRule, "role", Value::string(runtime::kRuleGame)));
    apply(game, edit::setField(game, gameRule, "title", Value::string("Scoring")));
    apply(game, edit::setAttachment(game, gameRule, "lua", "-- scoring\n"));
    expect(runtime::ruleRunsIn(game, *game.find(gameRule), custom) &&
               !runtime::ruleRunsIn(game, *game.find(gameRule), original),
           "a game rule runs in the custom game, not beside the ROM");
    auto hasFile = [&](const runtime::RuntimePart& part, const std::string& word) {
        for (const runtime::GeneratedFile& file : part.files) {
            if (file.path.find(word) != std::string::npos) {
                return true;
            }
        }
        return false;
    };
    expect(hasFile(runtime::generateRuntimePart(runtime::resolveVariant(game, custom)), "scoring") &&
               !hasFile(runtime::generateRuntimePart(runtime::resolveVariant(game, original)),
                        "scoring"),
           "and is written to its game folder only");

    // Each variant is checked; a disabled one is not.
    apply(game, edit::setField(game, custom, "enabled", Value::boolean(false)));
    expect(runtime::defaultVariant(game)->id == original, "the default is the enabled one");
    for (const validate::Issue& issue : validate::validate(game)) {
        expect(issue.componentId != custom, "a disabled variant is not checked");
    }

    // Deleting the variant takes its DIP switches along and leaves the rule for all.
    apply(game, edit::removeComponent(game, original));
    expect(!game.find(dip) && runtime::variants(game).size() == 1, "its DIP switch went with it");
}

// libppuc's own validator on a generated io-boards.yaml, when it is built.
void expectLibppucAccepts(const std::string& yaml, const std::string& what)
{
#ifdef PPUC_CONFIG_LIBPPUC_CHECK
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "io-boards.yaml";
    std::ofstream(file) << yaml;
    const std::filesystem::path log = folder.path() / "libppuc.log";
    const std::string command = std::string("\"") + PPUC_CONFIG_LIBPPUC_CHECK + "\" \"" +
                                file.string() + "\" > \"" + log.string() + "\" 2>&1";
    const int status = std::system(command.c_str());
    expect(status == 0, "libppuc accepts " + what + ":\n" +
                            io::readTextFile(log).value_or(std::string()));
#else
    (void)yaml;
    std::cout << "skipped: libppuc's check of " << what << " (no libppuc-check)\n";
#endif
}

// The lamp numbers of the LEDs in one game folder's io-boards.yaml.
std::vector<int64_t> ledLampNumbers(const runtime::RuntimePart& part)
{
    std::vector<int64_t> numbers;
    const io::YamlParseResult boards = io::parseYaml(fileOf(part, runtime::kIoBoardsFile));
    const Value* strings = boards.document.find("ledStripes");
    for (const Value& string : strings && strings->isList() ? strings->items()
                                                            : std::vector<Value>()) {
        const Value* lamps = string.find("lamps");
        for (const Value& lamp : lamps && lamps->isList() ? lamps->items() : std::vector<Value>()) {
            expect(!lamp.find("variantNumber") && !lamp.find("numberVariants"),
                   "the variant number is the editor's, never written");
            numbers.push_back(model::intField(lamp, "number"));
        }
    }
    return numbers;
}

// An LED may have a lamp number of its own in some variants: the ROM drives two devices by one
// lamp, a custom game lights them apart. The other variants keep the machine's number.
void testVariantLampNumbers()
{
    model::Game game = importMinimal();
    const std::string original = runtime::variants(game).front()->id;
    std::string custom;
    apply(game, edit::addComponent(game, ComponentKind::Variant, game.game().id, &custom));

    const std::vector<const Component*> leds = game.ofKind(ComponentKind::Led);
    expect(leds.size() == 1 && model::intField(leds.front()->fields, "number") == 11,
           "the fixture's LED is lamp 11");
    const std::string led = leds.front()->id;
    expect(model::isAuthoringKey(ComponentKind::Led, "variantNumber") &&
               model::isAuthoringKey(ComponentKind::Led, "numberVariants"),
           "both keys are the editor's");

    // Half of it is a warning, and changes nothing.
    apply(game, edit::setField(game, led, "variantNumber", Value::integer(111)));
    bool warned = false;
    for (const validate::Issue& issue : validate::validate(game)) {
        warned = warned || (issue.componentId == led && issue.field == "numberVariants");
    }
    expect(warned, "a variant number in no variant is a warning");
    expect(ledLampNumbers(runtime::generateRuntimePart(runtime::resolveVariant(game, custom))) ==
               std::vector<int64_t>{11},
           "and the LED keeps its number");

    Value only = Value::list();
    only.push(Value::string(custom));
    apply(game, edit::setField(game, led, "numberVariants", only));
    for (const validate::Issue& issue : validate::validate(game)) {
        expect(issue.componentId != led, "the LED is fine: " + issue.message);
    }
    const runtime::RuntimePart first =
        runtime::generateRuntimePart(runtime::resolveVariant(game, original));
    const runtime::RuntimePart second =
        runtime::generateRuntimePart(runtime::resolveVariant(game, custom));
    expect(ledLampNumbers(first) == std::vector<int64_t>{11}, "the original keeps lamp 11");
    expect(ledLampNumbers(second) == std::vector<int64_t>{111},
           "the custom game's io-boards.yaml has its own number");
    expectLibppucAccepts(fileOf(second, runtime::kIoBoardsFile), "a variant's own lamp number");
    expect(runtime::variantNumber(*game.find(led), custom) == 111 &&
               !runtime::variantNumber(*game.find(led), original),
           "variantNumber() says which");

    // Deleting the variant takes it out of the list; the LED is the machine's again.
    apply(game, edit::removeComponent(game, custom));
    const Value* named = game.find(led)->fields.find("numberVariants");
    expect(named && named->isList() && named->items().empty(),
           "a deleted variant leaves the list");
}

// Rules without a role get one: a custom game's are its game rules, a ROM's are effects.
void testRuleRoles()
{
    model::Game scripted = runtime::newGame("Custom");
    model::setFieldAt(scripted.game().fields, "ini.Game.Engine", Value::string("script"));
    Component& own = scripted.add(ComponentKind::Rule, Value::map());
    const std::string ownId = own.id;
    runtime::ensureVariant(scripted);
    expect(runtime::ruleRole(*scripted.find(ownId)) == runtime::kRuleGame,
           "a custom game's rule is a game rule");

    model::Game rom = runtime::newGame("ROM");
    Component& effect = rom.add(ComponentKind::Rule, Value::map());
    const std::string effectId = effect.id;
    runtime::ensureVariant(rom);
    expect(runtime::ruleRole(*rom.find(effectId)) == runtime::kRuleEffect,
           "a ROM game's rule is an effect");
}

// The exports: one variant, all of them for the start menu, a custom game for VPX.
void testExports()
{
    model::Game game = importMinimal();
    game.game().fields.set("title", Value::string("Minimal"));
    const std::string original = runtime::variants(game).front()->id;
    std::string custom;
    apply(game, edit::addComponent(game, ComponentKind::Variant, game.game().id, &custom));
    apply(game, edit::setField(game, custom, "title", Value::string("Trinity")));
    apply(game, edit::setField(game, custom, "ini.Game.AltSoundHardware", std::nullopt));
    apply(game, edit::setField(game, original, "ini.Game.AltSoundHardware",
                               Value::string("wpcs")));
    apply(game, edit::setField(game, std::string(game.game().id), "ioBoards.coinDoorClosedSwitch",
                               Value::integer(22)));
    test::TemporaryFolder folder;

    // One variant.
    const std::filesystem::path one = folder.path() / "one";
    expect(project::exportVariant(game, custom, one).ok, "a variant exports");
    const std::optional<std::string> oneIni = io::readTextFile(one / runtime::kIniFile);
    expect(oneIni && oneIni->find("Engine=script") != std::string::npos,
           "as its own game folder");

    // All of them for ppuc-menu.
    std::vector<std::string> names;
    const std::filesystem::path games = folder.path() / "games";
    const project::ExportResult menu = project::exportStartMenu(game, games, &names);
    expect(menu.ok && names.size() == 2 && names[0] == "minimal" && names[1] == "minimal-trinity",
           "a folder for each variant: " + (names.empty() ? std::string() : names[0]));
    const std::optional<std::string> firstIni = io::readTextFile(games / names[0] / runtime::kIniFile);
    const std::optional<std::string> secondIni =
        io::readTextFile(games / names[1] / runtime::kIniFile);
    expect(firstIni && firstIni->find("Title=Minimal") != std::string::npos &&
               firstIni->find("Order=10") != std::string::npos,
           "the original's card: the machine's title, first");
    expect(secondIni && secondIni->find("Title=Trinity") != std::string::npos &&
               secondIni->find("Order=20") != std::string::npos,
           "the custom game's card: its title, second");
    // The same wiring in both; what differs is a game's (DIP switches, switch groups, mechs).
    auto wiring = [&](const std::string& name) {
        Value document = io::readYamlFile(games / name / runtime::kIoBoardsFile).document;
        document.remove("dipSwitches");
        for (const std::string& key : runtime::variantIoBoardsKeys()) {
            document.remove(key);
        }
        return document;
    };
    std::string where;
    expect(test::sameDocument(wiring(names[0]), wiring(names[1]), &where),
           "the same wiring in both: " + where);

    // VPX: the custom game beside the table, and the side-load file.
    const std::filesystem::path tables = folder.path() / "tables";
    std::filesystem::create_directories(tables);
    const std::filesystem::path table = tables / "Dirty Harry.vpx";
    expect(!project::exportForVpx(game, original, table).ok, "a ROM game does not go to VPX");
    expect(project::exportForVpx(game, custom, table).ok, "a custom game does");
    expect(std::filesystem::exists(tables / "ppuc" / "trinity" / runtime::kIniFile),
           "its game folder is in ppuc/ beside the table");
    const io::YamlParseResult sideLoad = io::readYamlFile(tables / "Dirty Harry.ppuc.yaml");
    expect(sideLoad.error.empty() &&
               model::textField(sideLoad.document, "game") == "ppuc/trinity" &&
               model::textField(sideLoad.document, "rom") == "minimal" &&
               model::textField(sideLoad.document, "altsoundHardware") == "wpcs" &&
               model::textField(sideLoad.document, "coinDoorClosedSwitch") == "22",
           "and <table>.ppuc.yaml names it, with the ROM the table asks for");
    apply(game, edit::setField(game, custom, "ini.Game.AltSoundHardware", Value::string("wpc95")));
    expect(project::exportForVpx(game, custom, table).ok, "again");
    expect(model::textField(io::readYamlFile(tables / "Dirty Harry.ppuc.yaml").document,
                            "altsoundHardware") == "wpc95",
           "the custom game's own sound board comes first");
    apply(game, edit::setField(game, custom, "ini.Game.Rom", Value::string("ppuc_trinity_01")));
    expect(project::exportForVpx(game, custom, table).ok, "once more");
    expect(model::textField(io::readYamlFile(tables / "Dirty Harry.ppuc.yaml").document, "rom") ==
               "ppuc_trinity_01",
           "and its own ROM name, which keeps its packs apart from the original's");
}

// Another game of the machine added as a variant: its settings follow the project's devices, and
// where its machine differs is listed.
void testImportAsVariant()
{
    model::Game project = importMinimal();
    project.game().fields.set("title", Value::string("Minimal"));
    model::Game other = importMinimal();
    other.game().fields.set("title", Value::string("Trinity"));
    const std::string otherVariant = runtime::variants(other).front()->id;
    apply(other, edit::setField(other, otherVariant, "ini.Game.Engine", Value::string("script")));
    // One switch wired differently.
    Component* sw = nullptr;
    for (Component& component : other.components()) {
        if (component.kind == ComponentKind::Switch &&
            model::intField(component.fields, "number") == 13) {
            sw = &component;
        }
    }
    expect(sw != nullptr, "switch 13 in the import");
    sw->fields.set("debounce", Value::integer(25));

    const edit::VariantImport imported = edit::importAsVariant(project, other);
    expect(!imported.variantId.empty(), "a new variant");
    bool listed = false;
    for (const text::Message& difference : imported.differences) {
        const std::string text = text::render(difference);
        listed = listed || (text.find("switches 13") != std::string::npos &&
                            text.find("debounce") != std::string::npos);
    }
    expect(listed && imported.differences.size() == 1,
           "the one difference is listed: switch 13's debounce");

    apply(project, imported.command);
    expect(runtime::variants(project).size() == 2, "the project has two variants");
    const Component* added = project.find(imported.variantId);
    expect(added && model::textField(added->fields, "title") == "Trinity" &&
               runtime::variantEngine(*added) == "script",
           "the import's, named after it, a custom game");
    // game.yaml's tilt switches now name the project's switches.
    const Value* tilt = model::fieldAt(added->fields, "gameYaml.tilt.switches");
    expect(tilt && tilt->isList() && !tilt->items().empty(), "its tilt switches");
    for (const Value& item : tilt->items()) {
        expect(!item.isString() || project.find(item.text()) != nullptr,
               "name the project's devices");
    }
    bool ruleCopied = false;
    for (const Component* rule : project.ofKind(ComponentKind::Rule)) {
        ruleCopied = ruleCopied || runtime::ruleRunsIn(project, *rule, imported.variantId);
    }
    expect(ruleCopied, "its rule came along");
    // Its game's files (the ROM) are the new variant's own; the machine's (the translite) are
    // not taken twice.
    bool rom = false;
    for (const edit::AssetChange& change : imported.command.assets) {
        expect(change.path.rfind(runtime::variantFilesPrefix(imported.variantId), 0) == 0,
               "a file of the import is the new variant's: " + change.path);
        expect(change.path.find("translite") == std::string::npos,
               "the machine's translite is not taken again");
        rom = rom || change.path.find("pinmame/roms/minimal.zip") != std::string::npos;
    }
    expect(rom, "the import's ROM is the new variant's");
    const model::Game second = runtime::resolveVariant(project, imported.variantId);
    expect(std::any_of(second.assets().begin(), second.assets().end(),
                       [](const model::Asset& asset) {
                           return asset.path == "pinmame/roms/minimal.zip";
                       }),
           "and in its game folder at its place");
}

// A project file from before variants opens as a machine with one.
void testOlderProjectGetsAVariant()
{
    test::TemporaryFolder folder;
    model::Game old = runtime::newGame("Old");
    model::setFieldAt(old.game().fields, "ini.Game.Rom", Value::string("old_l1"));
    model::setFieldAt(old.game().fields, "gameYaml.tilt.warnings", Value::integer(2));
    expect(runtime::variants(old).empty(), "made without a variant");
    const std::filesystem::path file = folder.path() / "old.ppuc";
    project::SaveOptions options;
    options.toolVersion = "test";
    options.author = "test";
    expect(project::saveProject(old, file, options).ok, "saved");

    project::OpenResult opened = project::openProject(file);
    expect(opened.game.has_value(), "opens");
    const std::vector<const Component*> variants = runtime::variants(*opened.game);
    expect(variants.size() == 1 && runtime::variantRom(*variants.front()) == "old_l1" &&
               model::fieldAt(variants.front()->fields, "gameYaml.tilt.warnings")->text() == "2",
           "with one variant holding its ROM and game.yaml");
}

} // namespace

// The packs' and rules' switches of ppuc.ini follow from what the variant holds unless the
// project sets them (runtime::derivedIniKeys).
void testDerivedIniKeys()
{
    model::Game game = importMinimal();
    const std::string variant = runtime::variants(game).front()->id;
    std::string ini = fileOf(runtime::generateRuntimePart(game), runtime::kIniFile);
    expect(ini.find("Rules=true") != std::string::npos,
           "the fixture's rule turns the rules on");
    expect(ini.find("AltSound=") == std::string::npos && ini.find("PUP=") == std::string::npos,
           "no pack, no switch written");

    model::Asset pack;
    pack.path = "pinmame/altsound/minimal/altsound.csv";
    pack.bytes = std::make_shared<const std::string>("ID,CHANNEL\n");
    game.assets().push_back(pack);
    model::Asset backglass;
    backglass.path = "Minimal.directB2S";
    backglass.bytes = std::make_shared<const std::string>("<B2S/>");
    game.assets().push_back(backglass);
    ini = fileOf(runtime::generateRuntimePart(game), runtime::kIniFile);
    expect(ini.find("AltSound=true") != std::string::npos && ini.find("B2S=true") != std::string::npos,
           "an AltSound pack and a backglass turn theirs on");

    apply(game, edit::setField(game, variant, "ini.Runtime.AltSound", Value::string("false")));
    ini = fileOf(runtime::generateRuntimePart(game), runtime::kIniFile);
    expect(ini.find("AltSound=false") != std::string::npos &&
               ini.find("AltSound=true") == std::string::npos,
           "what the project sets wins, false included");
    const std::vector<runtime::DerivedIniKey> derived =
        runtime::derivedIniKeys(runtime::resolveVariant(game, variant));
    expect(derived.size() == 3, "AltSound, B2S and Rules follow from the variant");
}

// The virtual DMD is a game's: an original ROM shows it on the backbox screen, a custom game its
// scoreboard. A project from before keeps it in every variant.
void testVirtualDmdIsAVariants()
{
    expect(runtime::isVariantIniKey("VirtualDMD", "Enabled") &&
               runtime::isVariantIniKey("VirtualDMD", "Screen") &&
               !runtime::isVariantIniKey("Translite", "Screen") &&
               !runtime::isVariantIniKey("ZeDMD", "Enabled"),
           "the virtual DMD a variant's, the screen and the DMDs the machine's");
    model::Game game = importMinimal();
    std::string custom;
    apply(game, edit::addComponent(game, ComponentKind::Variant, game.game().id, &custom));
    model::setFieldAt(game.game().fields, "ini.VirtualDMD.Enabled", Value::string("true"));
    model::setFieldAt(game.game().fields, "ini.VirtualDMD.Screen", Value::string("1"));
    apply(game, edit::setField(game, custom, "ini.VirtualDMD.Enabled", Value::string("false")));
    runtime::ensureVariant(game);
    const std::string original = runtime::variants(game).front()->id;
    expect(!model::fieldAt(game.game().fields, "ini.VirtualDMD"), "off the machine");
    expect(model::fieldAt(game.find(original)->fields, "ini.VirtualDMD.Enabled")->text() == "true" &&
               model::fieldAt(game.find(custom)->fields, "ini.VirtualDMD.Enabled")->text() ==
                   "false" &&
               model::fieldAt(game.find(custom)->fields, "ini.VirtualDMD.Screen")->text() == "1",
           "into each variant, what a variant set kept");
    const std::string customIni =
        fileOf(runtime::generateRuntimePart(runtime::resolveVariant(game, custom)),
               runtime::kIniFile);
    expect(customIni.find("[VirtualDMD]") != std::string::npos &&
               customIni.find("Enabled=false") != std::string::npos,
           "the custom game's folder has no virtual DMD");

    // A game turns off a DMD the machine has: its own Enabled over the machine's.
    model::setFieldAt(game.game().fields, "ini.Pixelcade.Enabled", Value::string("1"));
    apply(game, edit::setField(game, custom, "ini.Pixelcade.Enabled", Value::string("0")));
    const std::string withoutPixelcade =
        fileOf(runtime::generateRuntimePart(runtime::resolveVariant(game, custom)),
               runtime::kIniFile);
    const std::string withPixelcade =
        fileOf(runtime::generateRuntimePart(runtime::resolveVariant(game, original)),
               runtime::kIniFile);
    const auto pixelcade = [](const std::string& ini) {
        const std::size_t at = ini.find("[Pixelcade]");
        return at == std::string::npos ? std::string() : ini.substr(at, 30);
    };
    expect(pixelcade(withoutPixelcade).find("Enabled=0") != std::string::npos &&
               pixelcade(withPixelcade).find("Enabled=1") != std::string::npos,
           "one game without the Pixelcade, the other with it");

    // A colorization is a pack, unwrapped into pinmame/altcolor/<rom>/.
    const runtime::PackPlan plan =
        runtime::planPack(runtime::PackKind::AltColor, "dh_lx2", {"Dirty Harry/dh_lx2.cRZ"});
    expect(plan.error.empty() && plan.folder == "pinmame/altcolor/dh_lx2/" &&
               plan.files.size() == 1 &&
               plan.files.front().second == "pinmame/altcolor/dh_lx2/dh_lx2.cRZ",
           "a Serum colorization goes where PinMAME looks");
}

// Sound, attract mode and the media are a game's: an older project's are copied into every
// variant on load; the machine's files are a pool each variant takes from or leaves out of.
void testSoundAttractMediaAreAVariants()
{
    expect(runtime::isVariantIniKey("Audio", "Volume") &&
               runtime::isVariantIniKey("Audio", "MusicVolume") &&
               runtime::isVariantIniKey("Paths", "MusicGapMs") &&
               runtime::isVariantIniKey("Speech", "Greeting") &&
               runtime::isVariantIniKey("Attract", "Slides") &&
               !runtime::isVariantIniKey("Audio", "Rate") &&
               !runtime::isVariantIniKey("Runtime", "NoSound"),
           "the levels, the speech and attract mode a game's, the sound card the machine's");
    expect(model::iniPage("Audio", "Rate") == "operation" &&
               model::iniPage("Runtime", "NoSound") == "operation" &&
               model::iniPage("Audio", "Volume") == "sound",
           "the machine's sound settings on Operation");

    // An older project: the machine holds the game's sound, attract mode and music.
    model::Game game = importMinimal();
    std::string custom;
    apply(game, edit::addComponent(game, ComponentKind::Variant, game.game().id, &custom));
    const std::string original = runtime::variants(game).front()->id;
    model::setFieldAt(game.game().fields, "ini.Audio.Volume", Value::string("80"));
    model::setFieldAt(game.game().fields, "ini.Audio.Rate", Value::string("48000"));
    model::setFieldAt(game.game().fields, "ini.Attract.Slides", Value::string("false"));
    model::setFieldAt(game.game().fields, "ini.Speech.Greeting", Value::string("Hello"));
    Value tracks = Value::list();
    Value track = Value::map();
    track.set("file", Value::string("theme.mp3"));
    track.set("title", Value::string("Theme"));
    tracks.push(track);
    game.game().fields.set(runtime::kGameMusic, tracks);
    apply(game, edit::setField(game, custom, "ini.Audio.Volume", Value::string("60")));
    runtime::ensureVariant(game);
    const auto at = [&game](const std::string& id, const std::string& path) {
        const Value* value = model::fieldAt(game.find(id)->fields, path);
        return value ? value->text() : std::string();
    };
    expect(at(original, "ini.Audio.Volume") == "80" && at(custom, "ini.Audio.Volume") == "60" &&
               at(original, "ini.Attract.Slides") == "false" &&
               at(custom, "ini.Attract.Slides") == "false" &&
               at(custom, "ini.Speech.Greeting") == "Hello",
           "into every variant, what a variant set kept");
    expect(!model::fieldAt(game.game().fields, "ini.Audio.Volume") &&
               !model::fieldAt(game.game().fields, "ini.Attract") &&
               !model::fieldAt(game.game().fields, "ini.Speech") &&
               model::fieldAt(game.game().fields, "ini.Audio.Rate")->text() == "48000",
           "off the machine, the sound card's rate kept");
    expect(game.find(original)->fields.find(runtime::kGameMusic) &&
               game.find(custom)->fields.find(runtime::kGameMusic) &&
               !game.game().fields.find(runtime::kGameMusic),
           "the music list into every variant, off the machine");
    runtime::ensureVariant(game);
    expect(at(custom, "ini.Audio.Volume") == "60", "loading again changes nothing");

    // The machine's files: a pool; the custom game leaves the music and the translite out.
    for (const char* path : {"music/theme.mp3", "translite-off.png"}) {
        model::Asset asset;
        asset.path = path;
        asset.bytes = std::make_shared<const std::string>("x");
        game.assets().push_back(asset);
    }
    Value excluded = Value::list();
    excluded.push(Value::string("music/theme.mp3"));
    excluded.push(Value::string("translite-off.png"));
    apply(game, edit::setField(game, custom, runtime::kExcludeFiles, excluded));
    apply(game, edit::setField(game, custom, runtime::kGameMusic, Value::list()));
    const auto has = [](const model::Game& resolved, const std::string& path) {
        return std::any_of(resolved.assets().begin(), resolved.assets().end(),
                           [&](const model::Asset& asset) { return asset.path == path; });
    };
    const model::Game originalGame = runtime::resolveVariant(game, original);
    const model::Game customGame = runtime::resolveVariant(game, custom);
    expect(has(originalGame, "music/theme.mp3") && has(originalGame, "translite-off.png") &&
               !has(customGame, "music/theme.mp3") && !has(customGame, "translite-off.png"),
           "a variant leaves shared files out of its game folder only");
    expect(!customGame.game().fields.find(runtime::kExcludeFiles),
           "the list is the variant's own, not a setting of the game folder");
    expect(fileOf(runtime::generateRuntimePart(originalGame), runtime::kMusicTracksFile)
                   .find("Theme") != std::string::npos &&
               fileOf(runtime::generateRuntimePart(customGame), runtime::kMusicTracksFile).empty(),
           "one game with the music, the other without");
    const std::string originalIni =
        fileOf(runtime::generateRuntimePart(originalGame), runtime::kIniFile);
    const std::string customIni = fileOf(runtime::generateRuntimePart(customGame), runtime::kIniFile);
    expect(originalIni.find("Volume=80") != std::string::npos &&
               customIni.find("Volume=60") != std::string::npos &&
               customIni.find("Rate=48000") != std::string::npos,
           "each game folder's ppuc.ini with its own levels and the machine's rate");

    // A slide of one game's attract mode.
    std::string slide;
    apply(game, edit::addComponent(game, ComponentKind::Slide, game.game().id, &slide));
    apply(game, edit::setField(game, slide, "text", Value::string("Only here")));
    Value only = Value::list();
    only.push(Value::string(custom));
    apply(game, edit::setField(game, slide, "variants", only));
    expect(runtime::resolveVariant(game, custom).find(slide) != nullptr &&
               runtime::resolveVariant(game, original).find(slide) == nullptr,
           "a slide that names a variant is in that game only");
}

// The library: every file once, a pack as one entry, with its role and who uses it.
void testLibrary()
{
    model::Game game = importMinimal();
    const std::string variant = runtime::variants(game).front()->id;
    const std::string own = runtime::variantFilesPrefix(variant);
    auto add = [&](const std::string& path) {
        model::Asset asset;
        asset.path = path;
        asset.bytes = std::make_shared<const std::string>("x");
        game.assets().push_back(asset);
    };
    add(own + "pinmame/altcolor/minimal/minimal.cRZ");
    add(own + "pup/pupvideos/minimal/Topper/intro.mp4");
    add(own + "pup/pupvideos/minimal/screens.pup");
    add("slides/rules.png");
    std::string slide;
    apply(game, edit::addComponent(game, ComponentKind::Slide, game.game().id, &slide));
    apply(game, edit::setField(game, slide, "title", Value::string("How to play")));
    apply(game, edit::setField(game, slide, "image", Value::string("rules.png")));

    const std::vector<runtime::LibraryEntry> entries = runtime::library(game);
    auto find = [&](const std::string& place) -> const runtime::LibraryEntry* {
        for (const runtime::LibraryEntry& entry : entries) {
            if (entry.place == place) {
                return &entry;
            }
        }
        return nullptr;
    };
    const runtime::LibraryEntry* pup = find("pup/pupvideos/minimal/");
    expect(pup && pup->owner == variant && pup->paths.size() == 2 &&
               pup->role == runtime::AssetRole::Pack && pup->type == runtime::AssetType::PupPack,
           "a PUP pack is one entry, the variant's");
    const runtime::LibraryEntry* color = find("pinmame/altcolor/minimal/");
    expect(color && color->type == runtime::AssetType::Colorization, "the colorization too");
    const runtime::LibraryEntry* picture = find("slides/rules.png");
    expect(picture && picture->role == runtime::AssetRole::SlideImage &&
               picture->type == runtime::AssetType::Image && picture->usedBy.size() == 1 &&
               picture->usedBy.front() == "How to play",
           "a slide's picture, with the slide that shows it");
    const runtime::LibraryEntry* translite = find("translite-on.png");
    expect(translite && translite->role == runtime::AssetRole::Translite,
           "the fixture's translite");

    // Used elsewhere: the same sources at another place.
    const std::vector<model::Asset> moved = runtime::placedAt(game, *pup, "pup/pupvideos/other/");
    expect(moved.size() == 2 &&
               std::any_of(moved.begin(), moved.end(),
                           [](const model::Asset& asset) {
                               return asset.path == "pup/pupvideos/other/Topper/intro.mp4";
                           }),
           "a pack placed in another folder keeps its layout");
    expect(runtime::placedAt(game, *translite, "translite-off.png").front().path ==
               "translite-off.png",
           "a file placed under another name");
}

// Only the PPUC package's layout: path settings of older ones are taken out on opening, a ROM
// and a serial line moved where they belong now.
void testObsoletePathSettings()
{
    model::Game game = importMinimal();
    const std::string variant = runtime::variants(game).front()->id;
    model::Component* own = game.find(variant);
    own->fields.find(runtime::kGameIni)->find("Game")->remove("Rom");
    model::setFieldAt(own->fields, "ini.Paths.Rom", Value::string("minimal"));
    model::setFieldAt(own->fields, "ini.Runtime.PUPFolder", Value::string("/old/pup"));
    model::setFieldAt(game.game().fields, "ini.Paths.Serial", Value::string("/dev/ttyUSB0"));
    model::setFieldAt(game.game().fields, "ini.Paths.MusicFiles", Value::string("a.mp3,b.mp3"));
    model::setFieldAt(game.game().fields, "ini.Paths.MusicGapMs", Value::string("3000"));
    model::setFieldAt(game.game().fields, "ini.Paths.ConfigFile", Value::string(""));
    bool removed = false;
    const std::vector<text::Message> said = runtime::dropObsoleteIniKeys(game, &removed);
    expect(removed && said.size() == 4, "four with a value are said, the empty one is not");
    expect(model::fieldAt(own->fields, "ini.Game.Rom")->text() == "minimal" &&
               !model::fieldAt(own->fields, "ini.Paths") &&
               !model::fieldAt(own->fields, "ini.Runtime.PUPFolder"),
           "[Paths] Rom is [Game] Rom now; the PUP folder is dropped");
    expect(model::fieldAt(game.game().fields, "ioBoards.serialPort")->text() == "/dev/ttyUSB0" &&
               !model::fieldAt(game.game().fields, "ini.Paths.Serial") &&
               !model::fieldAt(game.game().fields, "ini.Paths.MusicFiles") &&
               model::fieldAt(game.game().fields, "ini.Paths.MusicGapMs")->text() == "3000",
           "the serial line is the machine's port; the music's gap stays, its list goes");
    bool again = true;
    expect(runtime::dropObsoleteIniKeys(game, &again).empty() && !again, "once is enough");
}

// A custom game's scoreboard: what its layout shows, where the rules set it, the files it names;
// a file it names that the game does not have is an error.
void testScoreboardFacts()
{
    model::Game game = runtime::newGame("Custom");
    model::setFieldAt(game.game().fields, "ini.Game.Engine", Value::string("script"));
    const std::string variant = runtime::ensureVariant(game);
    expect(runtime::scoreboardFacts(game, variant).present == false, "no scoreboard yet");
    const std::string prefix = runtime::variantFilesPrefix(variant) + "scoreboard/";
    const auto file = [&](const std::string& name, const std::string& bytes) {
        model::Asset asset;
        asset.bytes = std::make_shared<const std::string>(bytes);
        apply(game, edit::setAsset(game, prefix + name, std::move(asset)));
    };
    file("scoreboard.yaml", R"(scoreboard:
  size: [1920, 1080]
  frame: frame.png
  idle: idle.png
  font: Font.ttf
  callouts:
    spots:
      center: {x: 960, y: 470, size: 150}
  translations:
    de:
      texts: {"Player {player}": "Spieler {player}"}
  fields:
    - {type: text, text: "{value.mode}", x: 960, y: 40, size: 40}
    - {type: text, text: "Charge {value.charge}", x: 100, y: 40, size: 40, unless: tip}
    - {type: text, text: "{player.rank:ranks} {ball.bonus_x}X", x: 100, y: 90, size: 40}
    - {type: icons, source: player.bullets, count: 8, on: on.png, off: off.png, x: 1, y: 1}
)");
    file("frame.png", "png");
    file("Font.ttf", "ttf");
    file("on.png", "png");
    std::string rule;
    apply(game, edit::addComponent(game, ComponentKind::Rule, game.game().id, &rule));
    apply(game, edit::setField(game, rule, "title", Value::string("charge")));
    apply(game, edit::setAttachment(game, rule, "lua",
                                    "kit.scoreboard.set( \"charge\", tostring(n))\n"));

    const runtime::ScoreboardFacts facts = runtime::scoreboardFacts(game, variant);
    expect(facts.present && facts.error.empty() && facts.width == 1920 && facts.height == 1080 &&
               facts.fields == 4,
           "the layout is read");
    expect(facts.values.size() == 3 && facts.values[0].name == "mode" && facts.values[0].byKit &&
               facts.values[1].name == "charge" && facts.values[1].shown == 1 &&
               facts.values[1].setBy == std::vector<std::string>{"charge"} &&
               facts.values[2].name == "tip" && facts.values[2].hides == 1 &&
               facts.values[2].byKit,
           "each value with where it is set: a rule, or the kit");
    expect(facts.playerVariables == std::vector<std::string>{"rank", "bullets"} &&
               facts.ballVariables == std::vector<std::string>{"bonus_x"},
           "the player's and the ball's variables");
    expect(facts.languages == std::vector<std::string>{"de"} &&
               facts.spots == std::vector<std::string>{"center"},
           "its languages and callout spots");
    expect(facts.missing == std::vector<std::string>{"idle.png", "off.png"},
           "the files it names that the game does not have");
    int scoreboardErrors = 0;
    for (const validate::Issue& issue : validate::validate(game)) {
        scoreboardErrors += issue.field == "scoreboard" && issue.componentId == variant &&
                                    issue.severity == validate::Severity::Error
                                ? 1
                                : 0;
    }
    expect(scoreboardErrors == 2, "a missing file is an error of the variant's scoreboard");

    file("scoreboard.yaml", "scoreboard: [unclosed\n");
    expect(!runtime::scoreboardFacts(game, variant).error.empty(), "a broken layout says why");
}

void runVariantTests()
{
    testScoreboardFacts();
    testSoundAttractMediaAreAVariants();
    testImportIsOneVariant();
    testTwoVariants();
    testVariantLampNumbers();
    testRuleRoles();
    testExports();
    testImportAsVariant();
    testOlderProjectGetsAVariant();
    testDerivedIniKeys();
    testVirtualDmdIsAVariants();
    testLibrary();
    testObsoletePathSettings();
}
