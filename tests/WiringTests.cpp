// wiring.md: what is on which connector of which board, as config-tool's WiringDocument wrote it.

#include <string>

#include "TestSupport.h"
#include "edit/History.h"
#include "runtime/GameFolderImport.h"
#include "runtime/Wiring.h"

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
    contains(document, "- Address: 6 (selector value `110`)");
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

} // namespace

void runWiringTests()
{
    boardsAndDevices();
    matrices();
    std::cout << "checked: wiring.md\n";
}
