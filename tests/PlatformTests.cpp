// The platforms' numbers: switches below 1 as PinMAME has them, the game-on solenoid.

#include "TestSupport.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <set>

#include "edit/History.h"
#include "io/Yaml.h"
#include "model/BoardTypes.h"
#include "model/LampMatrix.h"
#include "model/Platforms.h"
#include "model/Schema.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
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

std::string switchWithNumber(const model::Game& game, int64_t number)
{
    for (const Component* device : game.ofKind(ComponentKind::Switch)) {
        if (model::intField(device->fields, "number") == number) {
            return device->id;
        }
    }
    test::fail("no switch " + std::to_string(number));
}

int64_t setting(const model::Game& game, const char* path)
{
    const Value* field = model::fieldAt(game.game().fields, path);
    return field ? field->toInteger().value_or(-1) : -1;
}

int gameOnWarnings(const model::Game& game)
{
    const std::vector<validate::Issue> issues = validate::validate(game);
    return static_cast<int>(std::count_if(issues.begin(), issues.end(), [](const auto& issue) {
        return issue.field == "ioBoards.gameOnSolenoid";
    }));
}

void expectLibppucAccepts(const std::string& yaml)
{
#ifdef PPUC_CONFIG_LIBPPUC_CHECK
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "io-boards.yaml";
    std::ofstream(file) << yaml;
    const std::string command = std::string("\"") + PPUC_CONFIG_LIBPPUC_CHECK + "\" \"" +
                                file.string() + "\"";
    expect(std::system(command.c_str()) == 0, "libppuc accepts a SAM's cabinet switches");
#else
    (void)yaml;
#endif
}

void testTable()
{
    std::set<std::string_view> names;
    for (const model::Platform& platform : model::platformList()) {
        expect(names.insert(platform.name).second, "every platform once");
        expect(!platform.matrixRule.empty() && !platform.gameOnSolenoids.empty(),
               "a platform's numbering and game-on solenoid");
        std::set<int> numbers;
        for (const model::CabinetSwitch& known : platform.cabinet) {
            expect(numbers.insert(known.number).second && known.number >= -15 &&
                       known.number < 200,
                   std::string(platform.name) + ": cabinet switch " + std::to_string(known.number));
        }
    }
    expect(model::platforms().size() == names.size() && names.count("SAM") &&
               names.count("SPIKE1") && names.count("GTS80"),
           "the schema offers all of them");
    expect(model::platformOf("SAM")->gameOnSolenoids.front() == 33 && !model::platformOf("X"),
           "a SAM's game-on solenoid is 33");
}

// The cabinet switches the VPX scripts lack or have for some of the games only, as PinMAME's
// drivers read them.
void testCabinets()
{
    const auto named = [](std::string_view platform, int number, std::string_view part) {
        for (const model::CabinetSwitch& known : model::platformOf(platform)->cabinet) {
            if (known.number == number) {
                return known.name.find(part) != std::string_view::npos;
            }
        }
        return false;
    };
    expect(named("STERN", 1, "Coin 1 (MPU-200)") && named("STERN", 9, "Coin 1 (MPU-100)") &&
               named("STERN", 8, "Slam Tilt (MPU-200)") &&
               named("STERN", 16, "Slam Tilt (MPU-100)"),
           "a Stern MPU-100 has its coins and slam tilt where a Bally has them");
    expect(named("GTS3", 3, "Start (alphanumeric)") && named("GTS3", 4, "Start (DMD)") &&
               named("GTS3", 6, "Coin Door"),
           "a System 3's start button is 3 without and 4 with a DMD");
    expect(named("BALLY6803", -7, "Self Test") && named("BALLY6803", 1, "Keypad Enter") &&
               named("BALLY6803", 28, "Keypad C"),
           "a 6803's self test and keypad");
    expect(named("WHITESTAR", 54, "Start") && named("WHITESTAR", 3, "Start (Apollo 13") &&
               named("WHITESTAR", 63, "Left Flipper") && named("WHITESTAR", 64, "Right Flipper"),
           "Apollo 13 and GoldenEye have their cabinet elsewhere");
    expect(named("CAPCOM", 9, "Slam Tilt") && named("CAPCOM", 29, "Slam Tilt (Breakshot)") &&
               named("CAPCOM", 30, "Tilt (Breakshot)"),
           "Breakshot has no switch board");
    expect(named("NUOVA", 6, "Start") && named("NUOVA", 9, "Coin 1") &&
               named("NUOVA", 16, "Slam Tilt") && named("NUOVA", -5, "Sound Diagnostic"),
           "a Nuova Bell has a Bally's cabinet");
    expect(named("HANKIN", 2, "Tilt") && named("HANKIN", 3, "Start") &&
               named("HANKIN", 9, "Slam Tilt") && named("HANKIN", 16, "Coin 1") &&
               named("HANKIN", -6, "CPU Diagnostic"),
           "a Hankin's cabinet is a Bally's with the rows the other way round");
    expect(model::platformOf("NUOVA")->gameOnSolenoids.front() == 19 &&
               model::platformOf("HANKIN")->gameOnSolenoids.front() == 19,
           "both have a Bally's game-on solenoid");
    expect(named("GTS80", 39, "Sound Test") && named("GTS80", 69, "Slam Tilt") &&
               !named("GTS80", -1, "") && named("GTS1", 56, "Audit Reset"),
           "the Gottliebs' test buttons, a System 80's as PinMAME offers them to ppuc");
    expect(named("GAMEPLAN", 2, "Start") && named("GAMEPLAN", 8, "Tilt") &&
               named("GAMEPLAN", 26, "Self Test") && named("GAMEPLAN", -6, "CPU Test"),
           "a Game Plan's cabinet");
    expect(named("ATARI2", 0, "Self Test") && named("ATARI2", 2, "Start") &&
               named("ATARI2", 48, "Tilt") &&
               model::platformOf("ATARI2")->flipperButtons == std::vector<int>({81, 83}),
           "an Atari counts its switches from 0, the flipper buttons too");
    expect(named("ALVING", 9, "Start") && named("ALVING", 10, "Tilt") &&
               named("ALVING", -7, "Test") &&
               model::platformOf("ALVING")->flipperButtons.front() == 114,
           "an Alvin G.'s cabinet");
    expect(named("SPINBALL", 34, "Start") && named("SPINBALL", 20, "Contact Test") &&
               model::platformOf("SPINBALL")->gameOnSolenoids == std::vector<int>({25, 5}),
           "a Spinball's cabinet, and Bushido's game-on solenoid beside the later games'");
    expect(named("TAITO", 0, "Coin 1") && named("TAITO", 10, "Start") &&
               named("TAITO", 30, "Tilt") &&
               model::platformOf("TAITO")->gameOnSolenoids.front() == 18 &&
               model::platformOf("TAITO")->flipperButtons.empty(),
           "a Taito's cabinet, its flipper buttons are out of reach");
    expect(named("PLAYMATIC1", 7, "Start") && named("PLAYMATIC1", 61, "Self Test") &&
               !named("PLAYMATIC1", 59, "") &&
               model::platformOf("PLAYMATIC1")->gameOnSolenoids.front() == 17,
           "a Playmatic's cabinet, the self test as PinMAME offers it to ppuc");
    expect(named("PLAYMATIC2", 4, "Start") && named("PLAYMATIC2", 7, "Tilt") &&
               named("PLAYMATIC4", 7, "Start") && named("PLAYMATIC4", 4, "Tilt") &&
               model::platformOf("PLAYMATIC2")->gameOnSolenoids.front() == 8 &&
               model::platformOf("PLAYMATIC4")->gameOnSolenoids.front() == 1,
           "the later Playmatics have start and tilt the other way round");
    expect(named("ZAC1", 3, "Start") && named("ZAC1", 1, "Tilt") && named("ZAC2", 9, "Start") &&
               named("ZAC2", 10, "Tilt") && named("ZAC2", 2, "Slam Tilt") &&
               model::platformOf("ZAC1")->gameOnSolenoids == std::vector<int>({33}) &&
               model::platformOf("ZAC2")->gameOnSolenoids == std::vector<int>({33}),
           "the Zaccarias' cabinets, with the game-on solenoid ppuc makes up");
    expect(named("INDER1", 53, "Start") && named("INDER1", 56, "Tilt") &&
               named("INDER2", 54, "Start") && named("INDER2", 53, "Tilt") &&
               model::platformOf("INDER1")->gameOnSolenoids == std::vector<int>({9}) &&
               model::platformOf("INDER2")->gameOnSolenoids == std::vector<int>({5}) &&
               model::platformOf("INDER1")->flipperButtons.front() == 131 &&
               model::platformOf("INDER2")->flipperButtons.front() == 151,
           "the two generations of Inder");
    expect(named("PEYPER", -4, "Start") && named("PEYPER", -5, "Tilt") &&
               model::platformOf("PEYPER")->gameOnSolenoids == std::vector<int>({30}) &&
               model::platformOf("PEYPER")->flipperButtons == std::vector<int>({101, 103}),
           "a Peyper has PinMAME's game-on solenoid and flipper buttons, not the script's");
    expect(named("MAC", 4, "Tilt") && named("MAC", 5, "Slam Tilt") &&
               named("CICPLAY", 4, "Slam Tilt") && named("CICPLAY", 5, "Tilt") &&
               model::platformOf("MAC")->gameOnSolenoids == std::vector<int>({33}) &&
               model::platformOf("CICPLAY")->gameOnSolenoids == std::vector<int>({9}),
           "MAC and CICPlay have the tilts the other way round and a game-on each");
    expect(named("LTD3", 30, "Start") && named("LTD3", -7, "Coin") &&
               model::platformOf("LTD3")->gameOnSolenoids == std::vector<int>({17}) &&
               !model::platformOf("LTD4"),
           "an LTD System III's cabinet, and no System 4");
}

void testNegativeSwitches()
{
    expect(model::busSwitchNumber(0) == 240 && model::busSwitchNumber(-3) == 243 &&
               model::busSwitchNumber(-15) == 255 && model::busSwitchNumber(-16) == -16 &&
               model::busSwitchNumber(1) == 1 && model::busSwitchNumber(243) == 243,
           "0 to -15 are 240 to 255");

    model::Game game = minimal();
    const std::string button = switchWithNumber(game, 112);
    const std::string start = switchWithNumber(game, 13);
    edit::applyChanges(game, edit::setField(game, button, "number", Value::integer(-2)), false);
    edit::applyChanges(game, edit::setField(game, start, "number", Value::integer(0)), false);

    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    std::string yaml;
    for (const runtime::GeneratedFile& file : part.files) {
        if (file.path == runtime::kIoBoardsFile) {
            yaml = file.bytes;
        }
    }
    const io::YamlParseResult document = io::parseYaml(yaml);
    expect(document.error.empty(), "io-boards.yaml reads");
    std::set<int64_t> written;
    for (const Value& device : document.document.find("switches")->items()) {
        written.insert(model::intField(device, "number"));
    }
    expect(written.count(242) && written.count(240) && !written.count(-2) && !written.count(0),
           "switches -2 and 0 are written as 242 and 240");
    const Value& flipper = document.document.find("pwmOutput")->items().front();
    expect(model::intField(flipper, "fastFlipSwitch") == 242,
           "a reference has the number the switch is written with");
    expectLibppucAccepts(yaml);

    // -2 and 242 are the same switch.
    edit::applyChanges(game, edit::setField(game, start, "number", Value::integer(242)), false);
    const std::vector<validate::Issue> issues = validate::validate(game);
    expect(std::any_of(issues.begin(), issues.end(),
                       [&](const auto& issue) {
                           return issue.severity == validate::Severity::Error &&
                                  issue.field == "number" &&
                                  (issue.componentId == start || issue.componentId == button);
                       }),
           "-2 beside 242 is a number used twice");
}

void testPlatformChange()
{
    model::Game game = minimal();
    const std::string id = game.game().id;
    const auto choose = [&](const char* platform) {
        const edit::Command command =
            edit::setField(game, id, "ioBoards.platform", Value::plain(platform));
        edit::applyChanges(game, command, false);
        return command;
    };
    const edit::Command toSam = choose("SAM");
    expect(setting(game, "ioBoards.gameOnSolenoid") == 33 &&
               setting(game, "ioBoards.coinDoorClosedSwitch") == 0,
           "WPC's numbers become a SAM's");
    edit::applyChanges(game, toSam, true);
    expect(setting(game, "ioBoards.gameOnSolenoid") == 31 &&
               setting(game, "ioBoards.coinDoorClosedSwitch") == 22,
           "one step to undo");
    edit::applyChanges(
        game, edit::setField(game, id, "ioBoards.gameOnSolenoid", Value::integer(12)), false);
    choose("SYS7");
    expect(setting(game, "ioBoards.gameOnSolenoid") == 12, "a number of the author's own stays");

    const std::vector<const Component*> variants = runtime::variants(game);
    const std::string played = variants.empty() ? id : variants.front()->id;
    edit::applyChanges(game, edit::setField(game, played, "ini.Game.Rom", Value::string("")), false);
    expect(gameOnWarnings(game) == 0, "without a ROM any solenoid is right");
    edit::applyChanges(game, edit::setField(game, played, "ini.Game.Rom", Value::string("bk_l4")),
                       false);
    expect(gameOnWarnings(game) == 1, "with a ROM the platform's solenoid is expected");
    edit::applyChanges(
        game, edit::setField(game, id, "ioBoards.gameOnSolenoid", Value::integer(25)), false);
    expect(gameOnWarnings(game) == 0, "System 7's is 25");
}

// The manuals' charts: a SAM's lamp 2 is beside lamp 1 on the next supply column, a System 11's
// below it on the next ground row.
void testLampMatrixPositions()
{
    const auto at = [](const char* platform, int64_t number, int rows,
                       const char* columns = "hi1") {
        return model::lampMatrixPosition(platform, number, rows, columns).value_or(-1);
    };
    expect(at("SAM", 1, 10) == 0 && at("SAM", 2, 10) == 10 && at("SAM", 9, 10) == 1 &&
               at("SAM", 64, 10) == 77 && at("SAM", 80, 10) == 79,
           "a SAM counts along the rows");
    expect(at("SAM", 81, 10) == -1 && at("SAM", 0, 10) == -1 && at("SAM", 65, 8) == -1,
           "an LED board's lamp, none, and a row the matrix has not");
    expect(at("WPC", 11, 8) == 0 && at("WPC", 12, 8) == 1 && at("WPC", 21, 8) == 8 &&
               at("WPC", 88, 8) == 63 && at("WPC", 19, 8) == -1 && at("WPC", 20, 8) == -1 &&
               at("WPC", 91, 8) == -1,
           "WPC has the column in the tens");
    expect(at("SYS11", 1, 8) == 0 && at("SYS11", 9, 8) == 8 && at("SYS11", 64, 8) == 63 &&
               at("DE", 2, 8) == 1 && at("SYS11", 9, 10) == 10,
           "the others count along the columns");
    // The first column on Hi_8, as in the board's sockets for a SAM's and a WPC's connector.
    expect(at("SAM", 1, 10, "hi8") == 70 && at("SAM", 8, 10, "hi8") == 0 &&
               at("SAM", 17, 10, "hi8") == 72 && at("SAM", 24, 10, "hi8") == 2 &&
               at("WPC", 11, 8, "hi8") == 56 && at("WPC", 88, 8, "hi8") == 7,
           "the columns from the other end");
    expect(model::lampMatrixColumns("SAM") == "hi8" && model::lampMatrixColumns("WPC") == "hi8" &&
               model::lampMatrixColumns("SYS11") == "hi1" && model::lampMatrixColumns("") == "hi1",
           "as the platform's connector fits the board");
    expect(at("GTS80", 5, 10) == -1 && at("", 5, 10) == -1, "no guess for an unknown matrix");

    model::Game game = minimal();
    const std::string id = game.game().id;
    edit::History history;
    const auto set = [&](const std::string& component, const char* key, int64_t value) {
        history.apply(game, edit::setField(game, component, key, Value::integer(value)));
    };
    const auto field = [&](const std::string& component, const char* key) {
        return model::intField(game.find(component)->fields, key, -1);
    };
    const auto warnings = [&](const std::string& component) {
        const std::vector<validate::Issue> issues = validate::validate(game);
        return std::count_if(issues.begin(), issues.end(), [&](const auto& issue) {
            return issue.componentId == component &&
                   issue.message.find("lamp matrix of") != std::string::npos;
        });
    };
    history.apply(game, edit::setField(game, id, "ioBoards.platform", Value::plain("SAM")));
    std::string board;
    history.apply(game, edit::addComponent(game, ComponentKind::Board, id, &board));
    history.apply(game, edit::setField(game, board, "type", Value::string("Out_8x10")));
    std::string matrix;
    history.apply(game, edit::addComponent(game, ComponentKind::LampMatrix, board, &matrix));
    expect(field(matrix, "rows") == 10 &&
               model::textField(game.find(matrix)->fields, "columns") == "hi8",
           "a SAM's matrix has ten rows, and its first column on Hi_8");
    std::string first;
    std::string second;
    history.apply(game, edit::addComponent(game, ComponentKind::MatrixLamp, matrix, &first));
    history.apply(game, edit::addComponent(game, ComponentKind::MatrixLamp, matrix, &second));
    expect(field(first, "number") == 1 && field(first, "port") == 70 &&
               field(second, "number") == 2 && field(second, "port") == 60,
           "a new lamp is where its number says");
    const auto columns = [&](std::optional<Value> value) {
        history.apply(game, edit::setField(game, matrix, "columns", std::move(value)));
    };
    columns(std::nullopt);
    expect(field(first, "port") == 70, "without a choice as the platform's connector");
    columns(Value::string("hi1"));
    expect(field(first, "port") == 0 && field(second, "port") == 10 && warnings(matrix) == 0,
           "the lamps follow the end the columns start at");
    history.undo(game);
    expect(field(first, "port") == 70 && field(second, "port") == 60, "in one step as well");
    history.redo(game);
    set(second, "number", 9);
    expect(field(second, "port") == 1, "it follows the number");
    history.undo(game);
    expect(field(second, "number") == 2 && field(second, "port") == 10, "in one step");
    set(matrix, "rows", 8);
    expect(field(second, "port") == 8, "it follows the matrix's rows");
    history.undo(game);
    expect(field(matrix, "rows") == 10 && field(second, "port") == 10, "in one step too");
    history.apply(game, edit::renumber(game, {first, second}, 17));
    expect(field(first, "port") == 2 && field(second, "port") == 12, "and when renumbered");
    expect(warnings(matrix) == 0, "nothing to say about lamps in their places");

    set(second, "port", 5);
    expect(warnings(matrix) == 1, "a lamp elsewhere is pointed out");
    set(second, "number", 20);
    expect(field(second, "port") == 5, "a position of the author's own stays");
    set(matrix, "rows", 8);
    history.apply(game, edit::placeMatrixLamps(game, matrix));
    expect(field(matrix, "rows") == 10 && field(second, "port") == 32 && warnings(matrix) == 0,
           "the button puts all of them in place, with the machine's rows");
    expect(edit::placeMatrixLamps(game, matrix).isEmpty(), "and has nothing left to do");

    // Only where a board runs the matrix.
    history.apply(game, edit::setField(game, board, "type", Value::string("IO_16_8_1")));
    set(second, "number", 33);
    expect(field(second, "port") == 32 && warnings(matrix) == 0,
           "no position without a board that runs the matrix");
}

} // namespace

void runPlatformTests()
{
    testTable();
    testCabinets();
    testNegativeSwitches();
    testPlatformChange();
    testLampMatrixPositions();
}
