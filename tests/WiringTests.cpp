// wiring.md: what is on which connector of which board, as config-tool's WiringDocument wrote it.

#include <string>

#include "TestSupport.h"
#include "edit/History.h"
#include "model/BoardTypes.h"
#include "runtime/GameFolderImport.h"
#include "runtime/Wiring.h"
#include "text/Message.h"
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

std::string idOf(const model::Game& game, ComponentKind kind, int64_t number)
{
    for (const Component* component : game.ofKind(kind)) {
        if (model::intField(component->fields, "number") == number) {
            return component->id;
        }
    }
    test::fail("no " + std::string(model::kindName(kind)) + " " + std::to_string(number));
}

void contains(const std::string& document, const std::string& part)
{
    expect(document.find(part) != std::string::npos, "wiring.md has: " + part + "\n\n" + document);
}

void lacks(const std::string& document, const std::string& part)
{
    expect(document.find(part) == std::string::npos, "wiring.md lacks: " + part);
}

void boardsAndDevices()
{
    model::Game game = minimal();
    const std::string document = runtime::wiringDocument(game);
    contains(document, "# Wiring: minimal\n");
    contains(document, "| 1 | Cabinet | IO_16_8_1 |");
    contains(document, "## Board 2: Playfield\n");
    // Board 2 has switch 2 ON; the virtual board has no switch to set.
    contains(document, "- Address: 2, set on the DIP switch marked ADDRESS:\n\n"
                       "| ADDRESS | 1 | 2 | 3 | 4 |\n| --- | --- | --- | --- | --- |\n"
                       "| Set to | OFF | **ON** | OFF | OFF |\n\n"
                       "Switch 1 is the lowest bit, ON is 1. The board does not read switch 4; "
                       "leave it OFF.\n");
    contains(document, "- Address: 6\n- **Virtual:**");
    contains(document, "- **Virtual:** declared for the host only.");
    // Switch 22 is on GPIO 3, connector 1 of the board.
    contains(document, "| 1 | 22 | Coin Door Closed |  |");
    contains(document, "| 1 | 112 | Lower Right Flipper Button | cabinet button |");
    // The LED string counted from 1, each of its 3 positions, the free ones too.
    contains(document, "| Position on string (from 1) | Number | Role | Description |");
    contains(document, "| 1 | 11 | lamp | Shoot Again |");
    contains(document, "| 2 |  | not used |  |");
    contains(document, "| 3 |  | not used |  |");
    lacks(document, "| 4 |  | not used |");
    lacks(document, "Wire (input)");
    lacks(document, "not on a port");
    // Board 1 has switches on connectors 1 and 2 only.
    const std::size_t board1 = document.find("## Board 1:");
    const std::size_t free = document.find("### Free ports\n\n", board1);
    expect(free != std::string::npos &&
               document.compare(free + 16, 10, "3, 4, 5, 6") == 0,
           "board 1's free connectors start at 3");

    // Cable colors add the wire columns; a pipe stays in its cell.
    edit::History history;
    const std::string coin = idOf(game, ComponentKind::Switch, 22);
    Value colors = Value::list();
    colors.push(Value::string("white-red"));
    colors.push(Value::string("black"));
    history.apply(game, edit::setField(game, coin, "cableColors", colors));
    history.apply(game, edit::setField(game, coin, "description", Value::string("Coin | Door")));
    const std::string colored = runtime::wiringDocument(game);
    contains(colored, "| Port | Switch | Description | Notes | Wire (input) | Wire (ground) |");
    contains(colored, "| 1 | 22 | Coin \\| Door |  | white-red | black |");
}

void matrices()
{
    model::Game game = minimal();
    edit::History history;
    const std::string cabinet = idOf(game, ComponentKind::Board, 1);
    std::string matrix;
    history.apply(game, edit::addComponent(game, ComponentKind::SwitchMatrix, cabinet, &matrix));
    history.apply(game, edit::setField(game, matrix, "rows", Value::integer(4)));
    std::string inside;
    std::string beyond;
    history.apply(game, edit::addComponent(game, ComponentKind::MatrixSwitch, matrix, &inside));
    history.apply(game, edit::setField(game, inside, "port", Value::integer(5)));
    history.apply(game, edit::setField(game, inside, "number", Value::integer(31)));
    history.apply(game, edit::addComponent(game, ComponentKind::MatrixSwitch, matrix, &beyond));
    history.apply(game, edit::setField(game, beyond, "port", Value::integer(17)));
    history.apply(game, edit::setField(game, beyond, "number", Value::integer(32)));
    const std::string document = runtime::wiringDocument(game);
    contains(document, "- Column (strobe) lines: ports 13, 14, 15, 16");
    contains(document, "- Row (return) lines: ports 9, 10, 11, 12");
    // Position 5 with 4 rows: column 1 (connector 14), row 1 (connector 10).
    contains(document, "| 31 |");
    contains(document, "| 14 | 10 | 5 |");
    contains(document, "| **5 - no such line on this board** | 10 | 17 |");

    // A lamp matrix on an Out_8x10: columns on 11-18, rows on 1-10.
    std::string lampBoard;
    history.apply(game, edit::addComponent(game, ComponentKind::Board, game.game().id, &lampBoard));
    history.apply(game, edit::setField(game, lampBoard, "type", Value::string("Out_8x10")));
    std::string lamps;
    history.apply(game, edit::addComponent(game, ComponentKind::LampMatrix, lampBoard, &lamps));
    history.apply(game, edit::setField(game, lamps, "rows", Value::integer(10)));
    std::string lamp;
    history.apply(game, edit::addComponent(game, ComponentKind::MatrixLamp, lamps, &lamp));
    history.apply(game, edit::setField(game, lamp, "port", Value::integer(12)));
    const std::string withLamps = runtime::wiringDocument(game);
    contains(withLamps, "- Column lines (high side): ports 11, 12, 13, 14, 15, 16, 17, 18");
    contains(withLamps, "- Row lines (low side): ports 1, 2, 3, 4, 5, 6, 7, 8, 9, 10");
    contains(withLamps, "| 12 | 3 | 12 |");
}

std::string switchesText(const std::vector<model::AddressSwitch>& switches)
{
    std::string result;
    for (const model::AddressSwitch& position : switches) {
        result += position.on ? '1' : '0';
        result += position.read ? "" : "-";
    }
    return result;
}

// The address DIP switch for every number and board type, as io-boards reads it: switch 1 the
// lowest bit, ON a 1, switch 4 not read (IOBoardController::initializeBoardIdentity()).
void addressSwitches()
{
    for (const std::string type : {"", "IO_16_8_1", "IO_16x8_matrix", "Out_8x10", "Opto_16",
                                   "Future_Board"}) {
        expect(model::highestAddress(type) == 7, "every board takes 0 to 7: " + type);
        for (int64_t number = 0; number <= 7; ++number) {
            const std::vector<model::AddressSwitch> switches =
                model::addressSwitches(type, number);
            expect(switches.size() == 4 && model::addressRefusal(type, number).empty(),
                   "number " + std::to_string(number) + " can be set on " + type);
            int64_t read = 0;
            for (std::size_t i = 0; i < switches.size(); ++i) {
                expect(switches[i].label == static_cast<int>(i) + 1, "labelled 1 to 4");
                read |= switches[i].on && switches[i].read ? int64_t{1} << i : 0;
            }
            expect(read == number && !switches[3].on && !switches[3].read,
                   "the board reads the number back, switch 4 OFF and not read");
        }
        for (const int64_t number : {-1, 8, 9, 15, 16, 255}) {
            expect(model::addressSwitches(type, number).empty() &&
                       !model::addressRefusal(type, number).empty(),
                   "number " + std::to_string(number) + " cannot be set on " + type);
        }
    }
    // The examples of config-tool's documentation, as far as the boards take them.
    expect(switchesText(model::addressSwitches("IO_16_8_1", 0)) == "0000-", "0: all OFF");
    expect(switchesText(model::addressSwitches("IO_16_8_1", 1)) == "1000-", "1: switch 1");
    expect(switchesText(model::addressSwitches("IO_16_8_1", 2)) == "0100-", "2: switch 2");
    expect(switchesText(model::addressSwitches("IO_16_8_1", 5)) == "1010-", "5: 1 and 3");
    expect(switchesText(model::addressSwitches("Opto_16", 7)) == "1110-", "7: 1 to 3");
    expect(text::render(model::addressRefusal("", 9)) ==
               "board number 9 cannot be set on the address switch of IO_16_8_1: the board does "
               "not read switch 4 and would answer as number 1; use 0 to 7",
           "9 says what the board would answer as");
    expect(text::render(model::addressRefusal("Out_8x10", 16)) ==
               "board number 16 cannot be set on the address switch of Out_8x10; use 0 to 7",
           "16 is beyond the switch");

    // The check reports it on the number, for boards with hardware only; wiring.md says it.
    model::Game game = minimal();
    edit::History history;
    const std::string cabinet = idOf(game, ComponentKind::Board, 1);
    const std::string host = idOf(game, ComponentKind::Board, 6);
    history.apply(game, edit::setField(game, cabinet, "number", Value::integer(9)));
    history.apply(game, edit::setField(game, host, "number", Value::integer(12)));
    int cabinetErrors = 0;
    for (const validate::Issue& issue : validate::validate(game)) {
        expect(issue.componentId != host || issue.field != "number",
               "a virtual board has no switch to set");
        if (issue.componentId == cabinet && issue.field == "number" &&
            issue.severity == validate::Severity::Error &&
            issue.message.find("cannot be set on the address switch") != std::string::npos) {
            ++cabinetErrors;
        }
    }
    expect(cabinetErrors == 1, "board number 9 is an error");
    const std::string document = runtime::wiringDocument(game);
    contains(document, "- Address: 9. **This number cannot be set on the board's address "
                       "switch:** board number 9 cannot be set");
    contains(document, "- Address: 12\n- **Virtual:**");
}

} // namespace

void runWiringTests()
{
    boardsAndDevices();
    matrices();
    addressSwitches();
    std::cout << "checked: wiring.md\n";
}
