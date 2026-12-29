// Edit commands, undo and the checks, on the minimal game folder.

#include "TestSupport.h"
#include <algorithm>

#include "edit/Clipboard.h"
#include "edit/History.h"
#include "io/Yaml.h"
#include "model/IniKeys.h"
#include "model/IniPages.h"
#include "model/IniTiers.h"
#include "model/Lamps.h"
#include "model/Schema.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "validate/Checklist.h"
#include "validate/Validation.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

model::Game minimal()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    return std::move(*imported.game);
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

// The issues about one component and field.
std::vector<validate::Issue> issuesOf(const model::Game& game, const std::string& id,
                                      const std::string& field = {})
{
    std::vector<validate::Issue> found;
    for (const validate::Issue& issue : validate::validate(game)) {
        if (issue.componentId == id && (field.empty() || issue.field == field)) {
            found.push_back(issue);
        }
    }
    return found;
}

void testUndoRedoAndMerge()
{
    model::Game game = minimal();
    edit::History history;
    const std::string knocker = numbered(game, ComponentKind::Output, 7).id;

    history.apply(game, edit::setField(game, knocker, "maxPulseTime", Value::integer(3)));
    history.apply(game, edit::setField(game, knocker, "maxPulseTime", Value::integer(35)));
    expect(model::intField(game.find(knocker)->fields, "maxPulseTime") == 35, "the field is set");
    expect(history.isModified(), "the game is modified");
    history.undo(game);
    expect(model::intField(game.find(knocker)->fields, "maxPulseTime") == 30,
           "typing into one field is one step: undo goes back to before it");
    expect(!history.isModified() && !history.canUndo(), "and the game is as it was saved");
    history.redo(game);
    expect(model::intField(game.find(knocker)->fields, "maxPulseTime") == 35, "redo");

    history.markSaved();
    history.apply(game, edit::setField(game, knocker, "maxPulseTime", Value::integer(40)));
    history.undo(game);
    expect(model::intField(game.find(knocker)->fields, "maxPulseTime") == 35,
           "no merging across a save");
    expect(!history.isModified(), "back at the saved state");

    // Nothing to change is no command.
    edit::Command same = edit::setField(game, knocker, "maxPulseTime", Value::integer(35));
    expect(same.isEmpty(), "setting a field to its value is no change");

    // The game's nested settings.
    history.apply(game, edit::setField(game, game.game().id, "ioBoards.platform",
                                       Value::plain("SYS11")));
    expect(model::fieldAt(game.game().fields, "ioBoards.platform")->text() == "SYS11",
           "a nested game setting");
    history.apply(game, edit::setField(game, game.game().id, "ioBoards.boardFlippers",
                                       std::nullopt));
    history.undo(game);
    history.undo(game);
    expect(model::fieldAt(game.game().fields, "ioBoards.platform")->text() == "WPC",
           "and undone");
}

void testAddComponent()
{
    model::Game game = minimal();
    edit::History history;
    const std::string cabinet = numbered(game, ComponentKind::Board, 1).id;
    std::string id;
    history.apply(game, edit::addComponent(game, ComponentKind::Switch, cabinet, &id));
    const Component* added = game.find(id);
    expect(added != nullptr, "the switch is added");
    expect(model::intField(added->fields, "number") == 251, "one past the highest number");
    expect(added->fields.find("board")->text() == cabinet, "on its board");
    expect(model::intField(added->fields, "port") == 5,
           "on the first free input (GPIO 3 and 4 are taken)");
    expect(issuesOf(game, id).empty(), "a new switch is valid");

    std::string output;
    history.apply(game, edit::addComponent(game, ComponentKind::Output, cabinet, &output));
    expect(issuesOf(game, output).empty(), "a new coil is bounded and on an output");
    expect(model::intField(game.find(output)->fields, "port") == 20,
           "the knocker has GPIO 19, so the next output");

    history.undo(game);
    history.undo(game);
    expect(game.find(id) == nullptr && game.find(output) == nullptr, "undone");
}

void testRemoveComponent()
{
    model::Game game = minimal();
    const std::vector<Component> before = game.components();
    const Value gameBefore = game.game().fields;
    edit::History history;
    // IDs, not references: an edit moves the components around.
    const std::string playfield = numbered(game, ComponentKind::Board, 2).id;
    const std::string eos = numbered(game, ComponentKind::Switch, 111).id;

    // The EOS alone: the flipper loses it as a stop switch.
    history.apply(game, edit::removeComponent(game, eos));
    const Component& flipper = numbered(game, ComponentKind::Output, 45);
    expect(flipper.fields.find("stopSwitches")->items().empty(),
           "a removed switch leaves the lists that named it");
    history.undo(game);
    expect(numbered(game, ComponentKind::Output, 45).fields.find("stopSwitches")->items().size() ==
               1,
           "and comes back to them");

    // The board with everything on it.
    history.apply(game, edit::removeComponent(game, playfield));
    for (const Component& component : game.components()) {
        const Value* board = component.fields.find("board");
        const Value* string = component.fields.find("string");
        expect(!(board && board->text() == playfield), "nothing stays on a removed board");
        expect(!(string && game.find(string->text()) == nullptr),
               "an LED goes with its string");
    }
    history.undo(game);
    expect(game.components().size() == before.size(), "undo brings everything back");
    for (std::size_t i = 0; i < before.size(); ++i) {
        expect(game.components()[i].id == before[i].id &&
                   game.components()[i].fields == before[i].fields,
               "in its place, as it was");
    }
    expect(game.game().fields == gameBefore, "and the game as it was");
}

void testChecks()
{
    model::Game game = minimal();
    edit::History history;
    expect(validate::validate(game).empty(), "the minimal game has no issues");

    const std::string knocker = numbered(game, ComponentKind::Output, 7).id;
    history.apply(game, edit::setField(game, knocker, "maxPulseTime", Value::integer(0)));
    expect(!issuesOf(game, knocker, "maxPulseTime").empty(), "a coil nothing stops");
    history.apply(game, edit::setField(game, knocker, "holdPower", Value::integer(64)));
    history.apply(game, edit::setField(game, knocker, "holdPowerActivationTime",
                                       Value::integer(50)));
    expect(issuesOf(game, knocker).empty(), "hold power bounds it");

    const std::string flipper = numbered(game, ComponentKind::Output, 45).id;
    history.apply(game, edit::setField(game, flipper, "maxPulseTime", Value::integer(80)));
    expect(!issuesOf(game, flipper, "maxPulseTime").empty(),
           "a flipper power winding longer than 40 ms");
    history.apply(game, edit::setField(game, flipper, "holdWinding", Value::boolean(true)));
    expect(!issuesOf(game, flipper, "stopSwitches").empty(),
           "a hold winding with a stop switch");
    history.undo(game);
    history.undo(game);

    // A flipper with a single winding, a Stern SAM's: hold power instead of a second winding.
    const auto change = [&](const std::string& id, const char* field, Value value) {
        history.apply(game, edit::setField(game, id, field, std::move(value)));
    };
    change(flipper, "holdPower", Value::integer(51));
    change(flipper, "holdPowerActivationTime", Value::integer(30));
    for (const char* field : {"stopSwitches", "maxPulseTime"}) {
        const std::vector<validate::Issue> issues = issuesOf(game, flipper, field);
        expect(issues.size() == 1 && issues.front().severity == validate::Severity::Warning,
               "a stop switch or a short pulse drops a single winding");
    }
    // With a hold winding on its button it is a power winding, whatever its hold power.
    change(knocker, "holdWinding", Value::boolean(true));
    change(knocker, "fastFlipSwitch", *game.find(flipper)->fields.find("fastFlipSwitch"));
    expect(issuesOf(game, flipper).empty(), "a power winding may have a hold power as well");
    change(flipper, "maxPulseTime", Value::integer(0));
    expect(issuesOf(game, flipper, "maxPulseTime").front().severity == validate::Severity::Error,
           "and needs its 40 ms");
    history.undo(game);
    history.undo(game);
    history.undo(game);
    change(flipper, "maxPulseTime", Value::integer(0));
    expect(issuesOf(game, flipper, "maxPulseTime").empty(), "a single winding needs none");
    change(flipper, "stopSwitches", Value::list());
    expect(issuesOf(game, flipper).empty(), "a single winding as it should be");
    change(flipper, "maxPulseTime", Value::integer(5000));
    expect(issuesOf(game, flipper).empty(), "a long bound is somebody's choice");
    for (int step = 0; step < 5; ++step) {
        history.undo(game);
    }

    // A cool-down: for a coil the game fires again and again, never for a flipper winding.
    history.apply(game, edit::setField(game, knocker, "coolDownTime", Value::integer(1000)));
    expect(issuesOf(game, knocker, "coolDownTime").empty(), "a coil takes a cool-down");
    history.undo(game);
    history.apply(game, edit::setField(game, flipper, "coolDownTime", Value::integer(100)));
    expect(!issuesOf(game, flipper, "coolDownTime").empty(), "a flipper winding takes none");
    history.undo(game);

    const std::string coinDoor = numbered(game, ComponentKind::Switch, 22).id;
    history.apply(game, edit::setField(game, coinDoor, "port", Value::integer(19)));
    const std::vector<validate::Issue> port = issuesOf(game, coinDoor, "port");
    expect(!port.empty() && port.front().message.find("not a switch input") != std::string::npos,
           "a switch on an output");
    history.apply(game, edit::setField(game, coinDoor, "port", Value::integer(4)));
    bool shared = false;
    for (const validate::Issue& issue : validate::validate(game)) {
        shared = shared || issue.message.find("shares its port") != std::string::npos;
    }
    expect(shared, "two switches on one port");
    history.undo(game);
    history.undo(game);

    history.apply(game, edit::setField(game, coinDoor, "number", Value::integer(13)));
    expect(!validate::validate(game).empty(), "two switches with one number");
    history.undo(game);

    // Boards driving the flippers: a button on another board is refused.
    const std::string cabinetSwitch = numbered(game, ComponentKind::Switch, 13).id;
    history.apply(game, edit::setField(game, flipper, "fastFlipSwitch",
                                       Value::string(cabinetSwitch)));
    expect(!issuesOf(game, flipper, "fastFlipSwitch").empty() &&
               issuesOf(game, flipper, "fastFlipSwitch").front().severity ==
                   validate::Severity::Warning,
           "a button on another board works over the bus, a cycle later");
    history.apply(game, edit::setField(game, game.game().id, "ioBoards.boardFlippers",
                                       Value::boolean(true)));
    expect(issuesOf(game, flipper, "fastFlipSwitch").front().severity ==
               validate::Severity::Error,
           "but not when the boards drive the flippers");
    history.undo(game);
    history.undo(game);

    // An LED beyond its string.
    const std::string led = game.ofKind(ComponentKind::Led).front()->id;
    history.apply(game, edit::setField(game, led, "ledNumber", Value::integer(3)));
    expect(!issuesOf(game, led, "ledNumber").empty(), "an LED beyond the string's amount");
    history.undo(game);

    // A disabled device is not judged.
    history.apply(game, edit::setField(game, coinDoor, "port", Value::integer(19)));
    history.apply(game, edit::setField(game, coinDoor, "enabled", Value::boolean(false)));
    expect(issuesOf(game, coinDoor).empty(), "a disabled switch is not judged");
}

// A sling or a jet: the cool-down proposed with its switch, warned about without one.
// ppuc.ini's keys in tiers (model/IniTiers.h): every key has one, and a diagnostic saved in the
// project is warned about.
void testIniTiers()
{
    for (const model::IniKey& key : model::iniKeys()) {
        expect(model::hasIniTier(key.section, key.key),
               "[" + std::string(key.section) + "] " + std::string(key.key) +
                   " has no tier in model/IniTiers.cpp");
    }
    expect(model::iniTier("Game", "Rom") == model::IniTier::Important &&
               model::iniTier("Runtime", "DebugSwitches") == model::IniTier::RunTime &&
               model::iniTier("BenchTest", "CoilTest") == model::IniTier::RunTime &&
               model::iniTier("Runtime", "HardReset") == model::IniTier::Expert &&
               model::iniTier("Nowhere", "Unknown") == model::IniTier::Expert,
           "the tiers of a few keys");

    using model::ComponentKind;
    using model::Tier;
    expect(model::fieldSpec(ComponentKind::Output, "board")->tier == Tier::Important &&
               model::fieldSpec(ComponentKind::Output, "maxPulseTime")->tier == Tier::Important &&
               model::fieldSpec(ComponentKind::Output, "coolDownTime")->tier == Tier::Optional &&
               model::fieldSpec(ComponentKind::Output, "romSpeed")->tier == Tier::Expert &&
               model::fieldSpec(ComponentKind::Switch, "debounce")->tier == Tier::Expert &&
               model::fieldSpec(ComponentKind::Variant, "gameYaml.tilt.debounceMs")->tier ==
                   Tier::Expert,
           "the tiers of a few fields");

    // Every key on a page by task: a machine's on one of the machine's, a variant's on one of
    // the variant's ([Game] on its main page).
    const auto& machinePages = model::gamePages();
    const auto& variantPages = model::variantPages();
    const std::vector<std::string> displays = model::displayPages();
    for (const model::IniKey& key : model::iniKeys()) {
        std::string_view page = model::iniPage(key.section, key.key);
        // A display's page is below Displays.
        if (page.rfind("display:", 0) == 0) {
            expect(std::find(displays.begin(), displays.end(), page) != displays.end(),
                   std::string(page) + " is no display page");
            page = "display";
        }
        const auto& pages = runtime::isVariantIniKey(key.section, key.key) ? variantPages
                                                                            : machinePages;
        expect((key.section == "Game" && page.empty()) ||
                   std::find(pages.begin(), pages.end(), page) != pages.end(),
               "[" + std::string(key.section) + "] " + std::string(key.key) +
                   " is on no page of its level");
    }
    expect(model::variantPageTier("pinmame", "tilt") == Tier::Expert &&
               model::variantPageTier("script", "tilt") == Tier::Optional &&
               model::variantPageTier("script", "emGame") == Tier::Important &&
               model::variantPages("script").front() == "emGame",
           "a variant's pages by its type, what it needs first");
    Value variantFields = Value::map();
    expect(model::shownVariantPages("pinmame", variantFields, false) ==
                   std::vector<std::string_view>({"packs", "display", "sound", "attract", "media",
                                                  "playfield", "menu"}) &&
               model::shownVariantPages("pinmame", variantFields, true).size() == 11,
           "an original ROM's expert pages only with Show all settings");
    model::setFieldAt(variantFields, "ioBoards.coilGiMappings",
                      Value::string("placeholder"));
    const auto withMappings = model::shownVariantPages("pinmame", variantFields, false);
    expect(std::find(withMappings.begin(), withMappings.end(), "coilGiMappings") !=
               withMappings.end(),
           "or when they have something set");
    // Every DMD below Displays, a machine may have several; whether one is active is its
    // Enabled, or ppuc's default.
    // The virtual DMD is not among them: a game's use of the backbox screen.
    expect(model::iniGroup("Paths", "MusicGapMs") == "Audio" &&
               model::iniGroup("Audio", "Volume") == "Audio",
           "the music's gap with the levels, not under Paths");
    expect(model::displayPages().size() == model::dmdSections().size() &&
               model::displayPages().back() == "display:Translite",
           "every DMD and the translite below Displays");
    expect(model::dmdActive(nullptr, "ZeDMD") && !model::dmdActive(nullptr, "Pixelcade") &&
               !model::dmdActive(nullptr, "VirtualDMD"),
           "not set: ppuc's defaults, a ZeDMD on USB active");
    Value dmds = Value::map();
    model::setFieldAt(dmds, "ZeDMD.Enabled", Value::string("0"));
    model::setFieldAt(dmds, "Pixelcade.Enabled", Value::string("1"));
    model::setFieldAt(dmds, "VirtualDMD.Enabled", Value::string("true"));
    expect(!model::dmdActive(&dmds, "ZeDMD") && model::dmdActive(&dmds, "Pixelcade") &&
               model::dmdActive(&dmds, "VirtualDMD"),
           "several active at once, as set");
    expect(model::dmdEnabledText("VirtualDMD", true) == "true" &&
               model::dmdEnabledText("PIN2DMD", false) == "0",
           "Enabled as each section writes it");

    model::Game game = minimal();
    edit::History history;
    const std::string id = game.game().id;
    history.apply(game, edit::setField(game, id, "ini.Runtime.DebugSwitches",
                                       Value::string("false")));
    expect(issuesOf(game, id, "ini.Runtime.DebugSwitches").empty(),
           "a diagnostic set to false is no issue");
    history.apply(game, edit::setField(game, id, "ini.Runtime.DebugSwitches",
                                       Value::string("true")));
    history.apply(game, edit::setField(game, id, "ini.BenchTest.CoilTest", Value::string("true")));
    const std::vector<validate::Issue> debug = issuesOf(game, id, "ini.Runtime.DebugSwitches");
    expect(debug.size() == 1 && debug.front().severity == validate::Severity::Warning,
           "a diagnostic saved in the project is a warning");
    expect(issuesOf(game, id, "ini.BenchTest.CoilTest").size() == 1,
           "so is a bench test, which would run instead of the game");
}

// The start page's checklist (validate/Checklist.h): what each step lacks, the issues by step.
void testChecklist()
{
    using validate::Missing;
    using validate::Step;
    model::Game empty = runtime::newGame("Empty");
    runtime::ensureVariant(empty);
    const std::vector<validate::ChecklistStep> start = validate::checklist(empty, {});
    expect(start.size() == 4 && start[0].step == Step::Machine && !start[0].done() &&
               std::find(start[0].missing.begin(), start[0].missing.end(), Missing::Boards) !=
                   start[0].missing.end(),
           "a new project lacks its boards");
    expect(std::find(start[1].missing.begin(), start[1].missing.end(), Missing::Switches) !=
                   start[1].missing.end() &&
               std::find(start[2].missing.begin(), start[2].missing.end(), Missing::Rom) !=
                   start[2].missing.end(),
           "its switches, and its original ROM's ROM");

    model::Game game = minimal();
    const std::vector<validate::Issue> issues = validate::validate(game);
    const std::vector<validate::ChecklistStep> steps = validate::checklist(game, issues);
    expect(steps[0].count == static_cast<int>(game.ofKind(ComponentKind::Board).size()) &&
               steps[0].missing.empty(),
           "the minimal game has its platform and boards");
    int counted = 0;
    for (const validate::ChecklistStep& step : steps) {
        counted += step.errors + step.warnings;
    }
    expect(counted == static_cast<int>(issues.size()), "every issue counts in one step");

    // An error on a switch is the wiring's, and leads there.
    edit::History history;
    const std::string sw = numbered(game, ComponentKind::Switch, 13).id;
    const std::string other = numbered(game, ComponentKind::Switch, 22).id;
    history.apply(game, edit::setField(game, other, "number", Value::integer(13)));
    const std::vector<validate::ChecklistStep> clash =
        validate::checklist(game, validate::validate(game));
    expect(clash[1].errors > 0 && !clash[1].done() &&
               (clash[1].target == sw || clash[1].target == other),
           "a switch's error is the wiring step's, and Open goes to it");
}

void testKickSafeguards()
{
    model::Game game = minimal();
    edit::History history;
    const std::string knocker = numbered(game, ComponentKind::Output, 7).id;
    const std::string button = numbered(game, ComponentKind::Switch, 13).id;
    history.apply(game, edit::setField(game, knocker, "fastFlipSwitch", Value::string(button)));
    expect(model::intField(game.find(knocker)->fields, "coolDownTime") == 100,
           "a coil its switch now kicks gets the board's 100 ms proposed");
    expect(issuesOf(game, knocker, "coolDownTime").empty(), "and is not warned about");
    history.apply(game, edit::setField(game, knocker, "coolDownTime", Value::integer(0)));
    const std::vector<validate::Issue> missing = issuesOf(game, knocker, "coolDownTime");
    expect(missing.size() == 1 && missing.front().severity == validate::Severity::Warning,
           "a kick without a cool-down is a warning");
    history.undo(game);
    history.undo(game);
    expect(!game.find(knocker)->fields.find("coolDownTime"),
           "undoing the switch takes the proposal with it");

    const std::string flipper = numbered(game, ComponentKind::Output, 45).id;
    const Value flipperButton = *game.find(flipper)->fields.find("fastFlipSwitch");
    history.apply(game, edit::setField(game, flipper, "fastFlipSwitch", flipperButton));
    expect(!game.find(flipper)->fields.find("coolDownTime"), "a flipper winding gets none");

    history.apply(game, edit::setField(game, knocker, "type", Value::plain("motor")));
    history.apply(game, edit::setField(game, knocker, "maxPulseTime", Value::integer(0)));
    const std::vector<validate::Issue> motor = issuesOf(game, knocker, "maxPulseTime");
    expect(motor.size() == 1 && motor.front().severity == validate::Severity::Warning,
           "a motor nothing bounds is a warning");
    history.apply(game, edit::setField(game, knocker, "type", Value::plain("flasher")));
    const std::vector<validate::Issue> bulb = issuesOf(game, knocker, "maxPulseTime");
    expect(bulb.size() == 1 && bulb.front().severity == validate::Severity::Warning &&
               bulb.front().message.find("1000 ms") != std::string::npos,
           "a flasher bulb without a bound is a warning naming the board's fallback");
}

void testGiOutputs()
{
    model::Game game = minimal();
    edit::History history;
    const std::string knocker = game.ofKind(ComponentKind::Output).front()->id;
    const auto number = [&] {
        return model::intField(game.find(knocker)->fields, "number", -1);
    };
    const int64_t coil = number();
    history.apply(game, edit::setField(game, knocker, "number", Value::integer(4)));
    history.apply(game, edit::setField(game, knocker, "type", Value::plain("gi")));
    expect(model::isGiOutput(*game.find(knocker)) && number() == 1,
           "an output that becomes GI follows the first string, not its coil's number");
    expect(issuesOf(game, knocker, "number").empty(), "a GI string that exists");
    history.undo(game);
    expect(number() == 4, "one step with the type");
    history.redo(game);
    history.apply(game, edit::setField(game, knocker, "number", Value::integer(5)));
    expect(issuesOf(game, knocker, "number").empty(), "the fifth string");
    for (const int64_t none : {0, 6}) {
        history.apply(game, edit::setField(game, knocker, "number", Value::integer(none)));
        const std::vector<validate::Issue> issues = issuesOf(game, knocker, "number");
        expect(issues.size() == 1 && issues.front().severity == validate::Severity::Error,
               "a GI string that does not exist is an error");
    }
    history.apply(game, edit::setField(game, knocker, "type", Value::plain("coil")));
    history.apply(game, edit::setField(game, knocker, "number", Value::integer(coil)));
    expect(!model::isGiOutput(*game.find(knocker)), "and back");
}

void testMatrixChecks()
{
    model::Game game = minimal();
    edit::History history;
    const std::string cabinet = numbered(game, ComponentKind::Board, 1).id;
    std::string matrix;
    history.apply(game, edit::addComponent(game, ComponentKind::SwitchMatrix, cabinet, &matrix));
    expect(issuesOf(game, matrix).empty(), "an 8 row switch matrix on an IO_16_8_1");
    history.apply(game, edit::setField(game, matrix, "rows", Value::integer(6)));
    expect(!issuesOf(game, matrix, "rows").empty(), "an IO_16_8_1 takes 4 or 8 rows");
    history.apply(game, edit::setField(game, matrix, "rows", Value::integer(4)));
    std::string matrixSwitch;
    history.apply(game,
                  edit::addComponent(game, ComponentKind::MatrixSwitch, matrix, &matrixSwitch));
    history.apply(game, edit::setField(game, matrixSwitch, "port", Value::integer(16)));
    expect(!issuesOf(game, matrixSwitch, "port").empty(),
           "4 columns by 4 rows end at position 15");

    // IO_16_8_1's strobe and read delay: the read by three quarters of the strobe; written to
    // io-boards.yaml only when set.
    auto exported = [&](const char* key) -> const Value* {
        const Value document = runtime::ioBoardsDocument(game);
        const Value* written = document.find("switchMatrix");
        const Value* value = written ? written->find(key) : nullptr;
        static Value kept;
        if (!value) {
            return nullptr;
        }
        kept = *value;
        return &kept;
    };
    expect(!exported("strobeTime") && !exported("readDelay"), "unset, the board's defaults");
    history.apply(game, edit::setField(game, matrix, "readDelay", Value::integer(200)));
    expect(!issuesOf(game, matrix, "readDelay").empty()
               && issuesOf(game, matrix, "readDelay").front().message.find("187") != std::string::npos,
           "a 200 us read is past three quarters of the default 250 us strobe");
    history.apply(game, edit::setField(game, matrix, "strobeTime", Value::integer(1000)));
    expect(issuesOf(game, matrix).empty(), "with a 1000 us strobe it fits");
    expect(exported("strobeTime") && exported("strobeTime")->toInteger() == 1000
               && exported("readDelay") && exported("readDelay")->toInteger() == 200,
           "both are written to io-boards.yaml");
    history.apply(game, edit::setField(game, cabinet, "type", Value::string("IO_16x8_matrix")));
    expect(!issuesOf(game, matrix, "strobeTime").empty()
               && issuesOf(game, matrix, "strobeTime").front().message.find("own clock")
                   != std::string::npos,
           "IO_16x8_matrix refuses them: its scan has its own clock");
    history.undo(game);
    history.apply(game, edit::setField(game, matrix, "strobeTime", Value()));
    history.apply(game, edit::setField(game, matrix, "readDelay", Value()));

    std::string lampMatrix;
    history.apply(game,
                  edit::addComponent(game, ComponentKind::LampMatrix, cabinet, &lampMatrix));
    expect(!issuesOf(game, lampMatrix, "rows").empty() &&
               issuesOf(game, lampMatrix, "rows").front().message.find("Out_8x10") !=
                   std::string::npos,
           "a lamp matrix needs an Out_8x10");
}

void testSchema()
{
    for (const model::KindInfo& info : model::kinds()) {
        for (const model::FieldSpec& spec : model::fieldsOf(info.kind)) {
            if (spec.type == model::FieldType::Reference ||
                spec.type == model::FieldType::ReferenceList) {
                // The game's and a variant's are game.yaml's (runtime::gameBlockReferences()).
                const bool known = model::referenceKey(info.kind, spec.key) != nullptr ||
                                   info.kind == ComponentKind::Game ||
                                   info.kind == ComponentKind::Variant;
                expect(known, std::string(info.name) + "." + std::string(spec.key) +
                                  " is a reference the kind table knows");
            }
        }
    }
    Value fields = Value::map();
    model::setFieldAt(fields, "a.b.c", Value::integer(1));
    expect(model::fieldAt(fields, "a.b.c")->text() == "1", "a dotted path is created");
    model::setFieldAt(fields, "a.b.c", std::nullopt);
    expect(model::fieldAt(fields, "a.b.c") == nullptr, "and removed");
}

} // namespace

void testBulkEdits()
{
    model::Game game = minimal();
    edit::History history;
    const std::string coin = numbered(game, ComponentKind::Switch, 22).id;
    const std::string start = numbered(game, ComponentKind::Switch, 13).id;
    const std::string eos = numbered(game, ComponentKind::Switch, 111).id;

    // One field of several switches, one step.
    history.apply(game, edit::setFieldOfAll(game, {coin, start, eos}, "debounce",
                                            Value::integer(7)));
    for (const std::string& id : {coin, start, eos}) {
        expect(model::intField(game.find(id)->fields, "debounce") == 7, "debounce of all three");
    }
    expect(history.undoLabel() == "Change debounce of 3", "the label: " + history.undoLabel());
    history.undo(game);
    expect(model::intField(game.find(coin)->fields, "debounce") == 10 &&
               model::intField(game.find(eos)->fields, "debounce") == 2,
           "one undo takes all back");

    // Renumbering, in the order given.
    history.apply(game, edit::renumber(game, {eos, coin}, 40, 2));
    expect(model::intField(game.find(eos)->fields, "number") == 40 &&
               model::intField(game.find(coin)->fields, "number") == 42,
           "renumbered from 40 in steps of 2");
    history.undo(game);

    // Copies: the next numbers, free connectors, the other fields as they were.
    std::vector<std::string> copies;
    const std::size_t before = game.components().size();
    history.apply(game, edit::duplicateComponents(game, {coin, start}, &copies));
    expect(copies.size() == 2 && game.components().size() == before + 2, "two copies");
    const Component& first = *game.find(copies[0]);
    const Component& second = *game.find(copies[1]);
    expect(model::intField(first.fields, "number") == 251 &&
               model::intField(second.fields, "number") == 252,
           "the next free numbers");
    expect(model::textField(first.fields, "description") == "Coin Door Closed" &&
               model::intField(first.fields, "debounce") == 10,
           "the other fields are copied");
    expect(model::intField(first.fields, "port") != model::intField(second.fields, "port") &&
               model::intField(first.fields, "port") != 3 &&
               model::intField(first.fields, "port") != 4,
           "on connectors nothing else uses");
    expect(model::textField(first.fields, "board") ==
               model::textField(game.find(coin)->fields, "board"),
           "on the same board");
    bool duplicateError = false;
    for (const validate::Issue& issue : validate::validate(game)) {
        duplicateError = duplicateError || issue.severity == validate::Severity::Error;
    }
    expect(!duplicateError, "copies make no errors");
    history.undo(game);
    expect(game.components().size() == before, "the copies are undone");
    const std::string board = model::textField(game.find(coin)->fields, "board");
    // A board comes with its devices, on a free board number.
    std::vector<std::string> boardCopies;
    history.apply(game, edit::duplicateComponents(game, {board}, &boardCopies));
    expect(boardCopies.size() == 1, "a board is copied");
    const Component& boardCopy = *game.find(boardCopies.front());
    expect(model::intField(boardCopy.fields, "number") != model::intField(game.find(board)->fields, "number"),
           "on a board number of its own");
    expect(game.childrenOf(boardCopy.id, ComponentKind::Switch).size() ==
               game.childrenOf(board, ComponentKind::Switch).size(),
           "with its switches");
    history.undo(game);
}

void testAssets()
{
    model::Game game = minimal();
    edit::History history;
    const std::size_t before = game.assets().size();
    model::Asset image;
    image.bytes = std::make_shared<const std::string>("png");
    history.apply(game, edit::setAsset(game, "translite-off.png", image));
    expect(game.assets().size() == before + 1 && history.undoLabel() == "Add translite-off.png",
           "a file is added");
    model::Asset other;
    other.bytes = std::make_shared<const std::string>("other");
    history.apply(game, edit::setAsset(game, "translite-off.png", other));
    expect(game.assets().size() == before + 1, "and replaced");
    history.apply(game, edit::setAsset(game, "translite-off.png", std::nullopt));
    expect(game.assets().size() == before, "and removed");
    history.undo(game);
    history.undo(game);
    const auto found = std::find_if(game.assets().begin(), game.assets().end(),
                                    [](const model::Asset& a) { return a.path == "translite-off.png"; });
    expect(found != game.assets().end() && *found->bytes == "png", "undone to the first file");
    expect(edit::setAsset(game, "nothing.png", std::nullopt).isEmpty(),
           "removing what is not there is nothing");

    // Music titles become music/tracks.yaml.
    Value track = Value::map();
    track.set("file", Value::string("theme.ogg"));
    track.set("title", Value::string("Theme"));
    track.set("attribution", Value::string("by someone\nsomewhere"));
    Value tracks = Value::list();
    tracks.push(track);
    history.apply(game, edit::combine("Add theme.ogg",
                                      {edit::setAsset(game, "music/theme.ogg", image),
                                       edit::setField(game, game.game().id, runtime::kGameMusic,
                                                      tracks)}));
    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    const auto file = std::find_if(part.files.begin(), part.files.end(), [](const auto& f) {
        return f.path == runtime::kMusicTracksFile;
    });
    expect(file != part.files.end(), "music/tracks.yaml is generated");
    const io::YamlParseResult parsed = io::parseYaml(file->bytes);
    const Value* list = parsed.document.find("tracks");
    expect(list && list->items().size() == 1 &&
               model::textField(list->items()[0], "attribution") == "by someone\nsomewhere",
           "with the credit's lines");
    history.undo(game);
    expect(!game.game().fields.find(runtime::kGameMusic) &&
               std::none_of(game.assets().begin(), game.assets().end(),
                            [](const model::Asset& a) { return a.path == "music/theme.ogg"; }),
           "file and title are one step");
}

std::vector<validate::Issue> effectIssues(const model::Game& game, const std::string& id)
{
    std::vector<validate::Issue> found;
    for (const validate::Issue& issue : validate::validate(game)) {
        if (issue.componentId == id) {
            found.push_back(issue);
        }
    }
    return found;
}

void testEffects()
{
    model::Game game = minimal();
    edit::History history;
    const std::string string = game.ofKind(ComponentKind::LedString).front()->id;
    history.apply(game, edit::setField(game, string, "amount", Value::integer(20)));
    std::string effect;
    history.apply(game, edit::addComponent(game, ComponentKind::LedEffect, string, &effect));
    expect(effectIssues(game, effect).empty(), "a new LED effect is fine: one color, segment 0");

    // Colors: one to three.
    history.apply(game, edit::setField(game, effect, "colors", Value::list()));
    expect(!effectIssues(game, effect).empty() &&
               effectIssues(game, effect)[0].severity == validate::Severity::Error,
           "an LED effect without colors is an error");
    history.undo(game);

    // A trigger is all three or none, and reaches io-boards.yaml as libppuc reads it.
    history.apply(game, edit::setField(game, effect, "simpleTrigger.source", Value::string("switch")));
    expect(!effectIssues(game, effect).empty(), "half a trigger is an error");
    history.apply(game, edit::setField(game, effect, "simpleTrigger.number", Value::integer(22)));
    history.apply(game, edit::setField(game, effect, "simpleTrigger.value", Value::integer(1)));
    expect(effectIssues(game, effect).empty(), "a whole trigger is fine");

    // Segments by number; an effect names one of them.
    Value segments = Value::list();
    Value segment = Value::map();
    segment.set("number", Value::integer(3));
    segment.set("from", Value::integer(5));
    segment.set("to", Value::integer(9));
    segments.push(segment);
    history.apply(game, edit::setField(game, string, "segments", segments));
    expect(effectIssues(game, effect).size() == 1 &&
               effectIssues(game, effect)[0].severity == validate::Severity::Warning,
           "segment 0 is not one of the string's segments");
    history.apply(game, edit::setField(game, effect, "segment", Value::integer(3)));
    expect(effectIssues(game, effect).empty(), "segment 3 is");
    segment.set("to", Value::integer(25));
    segments.push(segment);
    history.apply(game, edit::setField(game, string, "segments", segments));
    const std::vector<validate::Issue> stringIssues = effectIssues(game, string);
    expect(stringIssues.size() == 2, "a segment beyond the string and a number used twice, not " +
                                         std::to_string(stringIssues.size()));

    const Value document = runtime::ioBoardsDocument(game);
    const Value* stripes = document.find("ledStripes");
    expect(stripes && stripes->isList(), "ledStripes");
    const Value& generated = stripes->items().front();
    const Value* effects = generated.find("effects");
    expect(effects && effects->items().size() == 1, "the effect is generated");
    const Value* trigger = effects->items()[0].find("simpleTrigger");
    expect(trigger && model::textField(*trigger, "source") == "switch" &&
               model::intField(*trigger, "number") == 22 && model::intField(*trigger, "value") == 1,
           "with its trigger as a map");
    expect(generated.find("segments") && generated.find("segments")->items().size() == 2 &&
               model::intField(generated.find("segments")->items()[0], "number") == 3,
           "and the string's segments with their numbers");
}

void testReferencesFollowRenumbering()
{
    model::Game game = minimal();
    edit::History history;
    const std::string knocker = numbered(game, ComponentKind::Output, 7).id;
    const std::string coin = numbered(game, ComponentKind::Switch, 22).id;
    const std::string gameId = game.game().id;
    history.apply(game, edit::setField(game, gameId, "gameYaml.emGame.names.coils.knocker",
                                       Value::string(knocker)));
    history.apply(game, edit::setField(game, gameId, "gameYaml.emGame.names.switches.coinDoor",
                                       Value::string(coin)));
    history.apply(game, edit::setField(game, gameId, "gameYaml.emGame.names.lamps.shootAgain",
                                       Value::integer(11)));
    Value lanes = Value::list();
    lanes.push(Value::string(coin));
    lanes.push(Value::integer(99));
    history.apply(game, edit::setField(game, gameId, "ioBoards.switchGroups.lanes.switches", lanes));

    history.apply(game, edit::setField(game, knocker, "number", Value::integer(8)));
    history.apply(game, edit::setField(game, coin, "number", Value::integer(77)));
    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    auto document = [&part](const std::string& path) {
        for (const runtime::GeneratedFile& file : part.files) {
            if (file.path == path) {
                return io::parseYaml(file.bytes).document;
            }
        }
        test::fail("no " + path);
    };
    const Value gameYaml = document(runtime::kGameFile);
    expect(model::intField(*model::fieldAt(gameYaml, "emGame.names.coils"), "knocker") == 8 &&
               model::intField(*model::fieldAt(gameYaml, "emGame.names.switches"), "coinDoor") == 77 &&
               model::intField(*model::fieldAt(gameYaml, "emGame.names.lamps"), "shootAgain") == 11,
           "names follow their devices' numbers; a lamp stays a number");
    const Value ioBoards = document(runtime::kIoBoardsFile);
    const Value* group = model::fieldAt(ioBoards, "switchGroups.lanes.switches");
    expect(group && group->items().size() == 2 && group->items()[0].text() == "77" &&
               group->items()[1].text() == "99",
           "a switch group follows its switch; a number nothing has stays");

    // Deleting the switch takes it out of the group and its name away.
    history.apply(game, edit::removeComponent(game, coin));
    expect(test::settingAt(game, "ioBoards.switchGroups.lanes.switches")->items().size() == 1,
           "out of the group");
    expect(!test::settingAt(game, "gameYaml.emGame.names.switches.coinDoor"),
           "its name is gone");
    expect(test::settingAt(game, "gameYaml.emGame.names.coils.knocker") != nullptr,
           "the others stay");
}

std::vector<const Component*> ledsAt(const model::Game& game, const std::string& string,
                                     int64_t position)
{
    std::vector<const Component*> found;
    for (const Component* led : game.childrenOf(string, ComponentKind::Led)) {
        if (model::intField(led->fields, "ledNumber") == position) {
            found.push_back(led);
        }
    }
    return found;
}

void testLedHelpers()
{
    model::Game game = minimal();
    edit::History history;
    const std::string string = game.ofKind(ComponentKind::LedString).front()->id;
    const int64_t amount = model::intField(game.find(string)->fields, "amount");

    // A GI run: positions 1 to 30 (from 0, as io-boards.yaml has them; the tool says 2 to 31),
    // the string grows; position 0 is taken, so 0-2 is refused.
    edit::LedRun run;
    run.first = 0;
    run.last = 2;
    run.number = 4;
    std::string error;
    expect(edit::addLedRun(game, string, run, &error).isEmpty() &&
               error.find("1 (Shoot Again)") != std::string::npos,
           "a run over a taken position is refused: " + error);
    run.first = 1;
    run.last = 30;
    run.color = "80FFFFFF";
    history.apply(game, edit::addLedRun(game, string, run, &error));
    expect(game.childrenOf(string, ComponentKind::Led).size() == 31, "thirty GI LEDs and the lamp");
    const Component* gi = ledsAt(game, string, 12).front();
    expect(model::textField(gi->fields, "description") == "GI 13" &&
               model::intField(gi->fields, "number") == 4 &&
               model::textField(gi->fields, "ledRole") == "gi" &&
               model::textField(gi->fields, "color") == "80FFFFFF",
           "each named after its position counted from 1, with the string's number, role and color");
    expect(model::intField(game.find(string)->fields, "amount") == std::max<int64_t>(amount, 31),
           "the string grows to the run");
    expect(history.undoLabel() == "Add 30 LEDs", "one step");

    // Segments bring segment LEDs where no other LED is, and take them away again.
    Value segments = Value::list();
    Value segment = Value::map();
    segment.set("number", Value::integer(1));
    segment.set("from", Value::integer(28));
    segment.set("to", Value::integer(34));
    segments.push(segment);
    history.apply(game, edit::setField(game, string, "amount", Value::integer(40)));
    history.apply(game, edit::withSegmentLeds(game, edit::setField(game, string, "segments", segments)));
    expect(ledsAt(game, string, 33).size() == 1 &&
               model::textField(ledsAt(game, string, 33).front()->fields, "ledRole") == "segment" &&
               model::textField(ledsAt(game, string, 33).front()->fields, "description") ==
                   "Playfield lamps segment 1 LED 34",
           "a segment LED at 33, named after position 34 counted from 1");
    expect(ledsAt(game, string, 29).size() == 1 &&
               model::textField(ledsAt(game, string, 29).front()->fields, "ledRole") == "gi",
           "none under the GI LED at 29");
    // Segments drawn anew: an LED that stays is named after the segment it is in now.
    {
        Value split = Value::list();
        Value low = Value::map();
        low.set("number", Value::integer(1));
        low.set("from", Value::integer(28));
        low.set("to", Value::integer(31));
        split.push(low);
        Value high = Value::map();
        high.set("number", Value::integer(2));
        high.set("from", Value::integer(32));
        high.set("to", Value::integer(34));
        split.push(high);
        const std::string kept = ledsAt(game, string, 33).front()->id;
        history.apply(game,
                      edit::withSegmentLeds(game, edit::setField(game, string, "segments", split)));
        expect(ledsAt(game, string, 33).size() == 1 && ledsAt(game, string, 33).front()->id == kept &&
                   model::textField(game.find(kept)->fields, "description") ==
                       "Playfield lamps segment 2 LED 34",
               "the LED at 33 stays, renamed to segment 2");
        expect(model::textField(ledsAt(game, string, 31).front()->fields, "description") ==
                   "Playfield lamps segment 1 LED 32",
               "the one at 31 keeps segment 1");
        history.undo(game);
        expect(model::textField(game.find(kept)->fields, "description") ==
                   "Playfield lamps segment 1 LED 34",
               "undone with the segments, in one step");
    }
    history.apply(game, edit::withSegmentLeds(game, edit::setField(game, string, "segments",
                                                                   std::nullopt)));
    expect(ledsAt(game, string, 33).empty(), "gone with the segment");
    expect(runtime::generateRuntimePart(game).issues.empty(), "segment LEDs are not written");

    // Shifting positions, and not below 0.
    const std::string lamp = ledsAt(game, string, 0).front()->id;
    expect(edit::shiftLedPositions(game, {lamp}, -1, &error).isEmpty(), "not below 0");
    history.apply(game, edit::shiftLedPositions(game, {gi->id}, 20, &error));
    expect(model::intField(game.find(gi->id)->fields, "ledNumber") == 32, "shifted by 20");

    // Rules in a new order.
    std::string second;
    history.apply(game, edit::addComponent(game, ComponentKind::Rule, {}, &second));
    const std::string first = game.ofKind(ComponentKind::Rule).front()->id;
    history.apply(game, edit::reorder(game, {second, first}));
    expect(model::intField(game.find(second)->fields, "weight") == 100 &&
               model::intField(game.find(first)->fields, "weight") == 200,
           "reordered by weight");
}

void testCopyAndPaste()
{
    model::Game game = minimal();
    edit::History history;
    // An output comes with its effects.
    const std::string flipper = numbered(game, ComponentKind::Output, 45).id;
    std::string effect;
    history.apply(game, edit::addComponent(game, ComponentKind::PwmEffect, flipper, &effect));
    const std::string copy = edit::copyComponents(game, {flipper});
    expect(edit::isCopiedComponents(copy) && !edit::isCopiedComponents("{}"), "a copy is recognised");

    // Into another game, onto one of its boards: new IDs, free number and connector, the
    // effect along, references to switches that game lacks dropped.
    model::Game other = minimal();
    edit::History otherHistory;
    const std::string cabinet = numbered(other, ComponentKind::Board, 1).id;
    edit::PasteResult pasted = edit::pasteComponents(other, copy, cabinet);
    expect(pasted.error.empty() && pasted.newIds.size() == 1, "pasted: " + pasted.error);
    otherHistory.apply(other, std::move(pasted.command));
    const Component& output = *other.find(pasted.newIds.front());
    expect(output.id != flipper && model::textField(output.fields, "board") == cabinet,
           "a new output on the cabinet board");
    expect(model::intField(output.fields, "number") != 45 || other.ofKind(ComponentKind::Output).size() == 1,
           "on a free number");
    expect(other.childrenOf(output.id, ComponentKind::PwmEffect).size() == 1, "with its effect");
    const std::vector<validate::Issue> issues = validate::validate(other);
    expect(std::none_of(issues.begin(), issues.end(),
                        [&](const validate::Issue& issue) {
                            return issue.componentId == output.id &&
                                   issue.severity == validate::Severity::Error &&
                                   issue.field == "port";
                        }),
           "on a connector nothing else uses");

    // A switch pasted with nothing chosen goes back onto its own board, which this game has.
    const std::string coin = numbered(game, ComponentKind::Switch, 22).id;
    pasted = edit::pasteComponents(game, edit::copyComponents(game, {coin}), {});
    expect(pasted.error.empty(), "onto its own board");
    // A switch into a game without its board, with nothing chosen: refused, saying what to choose.
    model::Game empty = runtime::newGame("Empty");
    pasted = edit::pasteComponents(empty, edit::copyComponents(game, {coin}), {});
    expect(!pasted.error.empty() && pasted.error.find("board") != std::string::npos,
           "a switch needs a board: " + pasted.error);
    // Not a copy at all.
    expect(!edit::pasteComponents(game, "hello", {}).error.empty(), "text is not a copy");
}

// "Polled for switches" false on a board without switches, as an imported io-boards.yaml writes
// it: the board's first switch puts it back on Automatic, so the switch is read.
void testFirstSwitchPollsTheBoard()
{
    model::Game game = minimal();
    edit::History history;
    std::string board;
    history.apply(game, edit::addComponent(game, ComponentKind::Board, game.game().id, &board));
    game.find(board)->fields.set("pollEvents", Value::boolean(false));
    expect(!model::boardHasSwitches(game, *game.find(board)), "the new board has no switch");

    std::string first;
    history.apply(game, edit::withPolledBoards(
                            game, edit::addComponent(game, ComponentKind::Switch, board, &first)));
    expect(!game.find(board)->fields.find("pollEvents"),
           "its first switch puts Polled for switches back on Automatic");
    expect(issuesOf(game, board).empty(), "and nothing warns");
    history.undo(game);
    expect(model::boardRefusesPolling(*game.find(board)) && !game.find(first),
           "one step: undo brings false back with the switch gone");
    history.redo(game);

    // Chosen with a switch on the board: kept, also when another switch comes.
    history.apply(game, edit::withPolledBoards(
                            game, edit::setField(game, board, "pollEvents", Value::boolean(false))));
    std::string second;
    history.apply(game, edit::withPolledBoards(
                            game, edit::addComponent(game, ComponentKind::Switch, board, &second)));
    expect(model::boardRefusesPolling(*game.find(board)), "a choice made with switches stays");
    bool warned = false;
    for (const validate::Issue& issue : issuesOf(game, board)) {
        warned = warned || issue.field == "pollEvents";
    }
    expect(warned, "a board with switches that is not polled is warned about");
}

void runEditTests()
{
    testSchema();
    testUndoRedoAndMerge();
    testAddComponent();
    testRemoveComponent();
    testChecks();
    testKickSafeguards();
    testIniTiers();
    testChecklist();
    testGiOutputs();
    testMatrixChecks();
    testBulkEdits();
    testAssets();
    testEffects();
    testReferencesFollowRenumbering();
    testLedHelpers();
    testCopyAndPaste();
    testFirstSwitchPollsTheBoard();
}
