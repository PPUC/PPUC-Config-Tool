// The boards' PCBs, where they are built in, the RS485 bus and its jumpers
// (model/BoardHardware.h): the project's fields, never the game folder's.

#include "TestSupport.h"

#include <cmath>

#include "model/BoardHardware.h"
#include "model/Schema.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"

using namespace ppucconfig;
using model::BusNote;
using model::Component;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

bool near(double a, double b)
{
    return std::fabs(a - b) < 1e-6;
}

std::string boardId(model::Game& game, const char* type, int number, int position,
                    const char* mount = "playfield")
{
    Value fields = Value::map();
    fields.set("description", Value::string("Board " + std::to_string(number)));
    fields.set("number", Value::integer(number));
    fields.set("type", Value::plain(type));
    if (position > 0) {
        fields.set("busPosition", Value::integer(position));
    }
    fields.set("mount", Value::plain(mount));
    return game.add(ComponentKind::Board, std::move(fields)).id;
}

std::vector<std::string> notesOf(const model::Game& game, const std::string& id)
{
    std::vector<std::string> texts;
    for (const BusNote& note : model::busNotes(game)) {
        if ((note.board ? note.board->id : std::string()) == id) {
            texts.push_back(text::render(note.text));
        }
    }
    return texts;
}

bool has(const std::vector<std::string>& texts, const std::string& part)
{
    for (const std::string& text : texts) {
        if (text.find(part) != std::string::npos) {
            return true;
        }
    }
    return false;
}

void setMaster(model::Game& game, const char* master, const char* resistors = nullptr)
{
    Value rs485 = Value::map();
    rs485.set("master", Value::plain(master));
    if (resistors) {
        rs485.set("adapterResistors", Value::plain(resistors));
    }
    game.game().fields.set("rs485", std::move(rs485));
}

void testHardware()
{
    const model::BoardHardware* io = model::boardHardware("IO_16_8_1");
    expect(io && io->widthMm == 100.0 && io->heightMm == 100.0 && io->terminationJumper == "JP2" &&
               io->biasJumpers == "JP1, JP3" &&
               io->url == "https://github.com/PPUC/Hardware_IO_16_8_1",
           "an IO_16_8_1: 100 x 100 mm, JP2 terminates, JP1 and JP3 bias");
    for (const char* type : {"IO_16x8_matrix", "Out_8x10", "Opto_16"}) {
        const model::BoardHardware* board = model::boardHardware(type);
        expect(board && board->terminationJumper == "JP1" && board->biasJumpers.empty() &&
                   board->heightMm == 67.3 &&
                   board->url == "https://github.com/PPUC/Hardware_" + std::string(type),
               std::string(type) + ": JP1 terminates, no bias");
    }
    expect(model::boardHardware("Opto_16")->widthMm == 99.7, "an Opto_16 is a little wider");
    expect(!model::boardHardware("Unknown_Board"), "a type the tool does not know");
}

void testPlacement()
{
    model::Game game;
    const std::string id = boardId(game, "Opto_16", 1, 1);
    Component& board = *game.find(id);
    expect(!model::undersidePlacement(board), "not placed yet");
    board.fields.set("underside", model::undersideValue({0.5, 0.25, -90}));
    const std::optional<model::UndersidePlacement> at = model::undersidePlacement(board);
    expect(at && near(at->x, 0.5) && near(at->y, 0.25) && near(at->rotation, 270),
           "placed, its turn in whole degrees from 0 up");

    const model::PlayfieldSize size = model::playfieldSize(game);
    expect(size.standard && near(size.widthMm, 514.35) && near(size.lengthMm, 1066.8),
           "a WPC playfield when the machine has no size");
    // Turned a quarter, the board is 67.3 mm across and 99.7 mm along the playfield.
    const auto outline = model::boardOutline(game, board, *at);
    double minX = 1;
    double maxX = 0;
    double minY = 1;
    double maxY = 0;
    for (const auto& [x, y] : outline) {
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
    }
    expect(outline.size() == 4 && std::fabs((maxX - minX) * 514.35 - 67.3) < 1e-3 &&
               std::fabs((maxY - minY) * 1066.8 - 99.7) < 1e-3,
           "turned, in its size on the playfield");
    Value sizeFields = Value::map();
    sizeFields.set("width", Value::integer(500));
    sizeFields.set("length", Value::integer(1000));
    game.game().fields.set("playfieldSize", std::move(sizeFields));
    expect(!model::playfieldSize(game).standard && near(model::playfieldSize(game).widthMm, 500),
           "the machine's own size");
}

void testBusNotes()
{
    model::Game game;
    const std::string first = boardId(game, "IO_16_8_1", 2, 1);
    const std::string middle = boardId(game, "Opto_16", 4, 2, "cabinet");
    const std::string last = boardId(game, "IO_16_8_1", 1, 3, "backbox");
    expect(model::busChain(game).size() == 3 && model::busChain(game)[0]->id == first &&
               model::busChain(game)[2]->id == last,
           "the chain by bus position, not by number");

    expect(has(notesOf(game, ""), "Set the bus master"), "without a master: set it");
    setMaster(game, "cpu");
    expect(has(notesOf(game, ""), "PPUC/CPU starts the bus"), "the PPUC/CPU starts it");
    expect(has(notesOf(game, last), "Last board on the RS485 bus: close JP2"),
           "the last board terminates: JP2 on an IO_16_8_1");
    expect(has(notesOf(game, middle), "leave JP1 open") && has(notesOf(game, first), "leave JP2 open"),
           "the others leave their termination open");
    expect(has(notesOf(game, first), "Leave JP1, JP3 open: the PPUC/CPU biases"),
           "and their bias, which the CPU does");

    setMaster(game, "usb", "none");
    expect(has(notesOf(game, first), "First board after the USB-RS485 adapter") &&
               has(notesOf(game, first), "close JP2 here"),
           "an adapter without termination: the first board terminates the start");
    expect(has(notesOf(game, first), "Close JP1, JP3 on this board and on no other"),
           "and biases the bus");
    expect(has(notesOf(game, last), "Leave JP1, JP3 open: board 2 (Board 2) biases the bus."),
           "the other IO_16_8_1 leaves its bias open");

    setMaster(game, "usb", "termination");
    expect(!has(notesOf(game, first), "First board after") &&
               has(notesOf(game, ""), "adapter terminates the start"),
           "an adapter with termination starts the bus itself");

    setMaster(game, "usb", "bias");
    expect(has(notesOf(game, first), "Leave JP1, JP3 open: the USB-RS485 adapter biases"),
           "an adapter with bias: no board biases");

    // An Opto_16 alone behind an adapter without bias: nothing can bias the bus.
    model::Game optos;
    boardId(optos, "Opto_16", 1, 1);
    boardId(optos, "Opto_16", 2, 0);
    setMaster(optos, "usb", "none");
    expect(has(notesOf(optos, ""), "Neither the USB-RS485 adapter nor a board"),
           "no bias anywhere is said");
    expect(has(notesOf(optos, ""), "Not on the RS485 bus yet: board 2 (Board 2)"),
           "a board without a bus position is named");
    expect(has(notesOf(optos, ""), "its one board terminates the other end"),
           "one board behind an adapter without termination: a resistor at the adapter");
}

// The cabinet's bottom and the backbox: boards placed there as seen, the bus master built in
// and placed as a board.
void testAreas()
{
    model::Game game;
    const model::AreaSize cabinet = model::areaSize(game, model::BoardMount::Cabinet);
    const model::AreaSize backbox = model::areaSize(game, model::BoardMount::Backbox);
    expect(cabinet.standard && near(cabinet.widthMm, 560) && near(cabinet.heightMm, 1310) &&
               backbox.standard && near(backbox.widthMm, 710) && near(backbox.heightMm, 710),
           "a standard cabinet's sizes when the machine has none");
    Value sizes = Value::map();
    sizes.set("width", Value::integer(600));
    game.game().fields.set("cabinetSize", std::move(sizes));
    expect(!model::areaSize(game, model::BoardMount::Cabinet).standard &&
               near(model::areaSize(game, model::BoardMount::Cabinet).widthMm, 600) &&
               near(model::areaSize(game, model::BoardMount::Cabinet).heightMm, 1310),
           "the machine's own width, the length a standard one's");
    expect(near(model::areaSize(game, model::BoardMount::Playfield).widthMm, 514.35),
           "the playfield's area is the playfield");

    // In the cabinet a board is seen from above: not mirrored as under the playfield.
    const std::string id = boardId(game, "IO_16_8_1", 1, 1);
    Component& board = *game.find(id);
    board.fields.set("mount", Value::plain("cabinet"));
    const auto seen = model::boardOutline(game, board, {0.5, 0.5, 0});
    expect(seen[0].first < seen[1].first && near((seen[1].first - seen[0].first) * 600, 100) &&
               near((seen[0].second - 0.5) * 1310, 50),
           "in the cabinet, its top edge from left to right as seen, in its size");
    board.fields.set("mount", Value::plain("playfield"));
    const auto below = model::boardOutline(game, board, {0.5, 0.5, 0});
    expect(below[0].first > below[1].first, "under the playfield, mirrored as before");

    // The bus master.
    expect(model::masterMount(game) == model::MasterMount::Unknown && !model::masterPlacement(game) &&
               model::masterArea(game) == model::BoardMount::Unknown,
           "a bus master built in nowhere yet");
    Value rs485 = Value::map();
    rs485.set("master", Value::plain("cpu"));
    rs485.set("masterMount", Value::plain("backbox"));
    rs485.set("masterPlace", model::undersideValue({0.25, 0.75, 45}));
    game.game().fields.set("rs485", std::move(rs485));
    const std::optional<model::UndersidePlacement> at = model::masterPlacement(game);
    expect(model::masterMount(game) == model::MasterMount::Backbox &&
               model::masterArea(game) == model::BoardMount::Backbox && at && near(at->x, 0.25) &&
               near(at->rotation, 45),
           "the PPUC/CPU in the backbox, placed there");
    game.game().fields.find("rs485")->set("masterMount", Value::plain("outside"));
    expect(model::masterMount(game) == model::MasterMount::Outside &&
               model::masterArea(game) == model::BoardMount::Unknown,
           "a USB adapter at a PC: outside every area");
    // The bus cable's corners between two stops.
    expect(model::busRoute(game, "a", "b").empty() && !model::withBusRoute(game, "a", "b", {}),
           "a straight bus without corners");
    std::optional<Value> route = model::withBusRoute(game, "a", "b", {{10.04, 20}, {30, 40.26}});
    expect(route && route->items().size() == 1, "corners between two stops");
    game.game().fields.find("rs485")->set("route", *route);
    route = model::withBusRoute(game, "b", "c", {{1, 2}});
    game.game().fields.find("rs485")->set("route", *route);
    const auto corners = model::busRoute(game, "a", "b");
    expect(corners.size() == 2 && near(corners[0].first, 10) && near(corners[1].second, 40.3) &&
               model::busRoute(game, "b", "c").size() == 1 && model::busRoute(game, "b", "a").empty(),
           "read back by their stops, in tenths of a millimetre, one way");
    route = model::withBusRoute(game, "a", "b", {});
    expect(route && route->items().size() == 1, "taken away, the other connection stays");
    game.game().fields.find("rs485")->set("route", *route);
    expect(!model::withBusRoute(game, "b", "c", {}), "the last taken away: no field");
    expect(near(model::masterSizeMm(model::BusMaster::Cpu).first, 100) &&
               near(model::masterSizeMm(model::BusMaster::Usb).second, 25),
           "the master's box");
}

void testNotInTheGameFolder()
{
    // A project from before the fields loads as it was: no mount, no bus, no notes but one.
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game& game = *imported.game;
    for (const Component* board : game.ofKind(ComponentKind::Board)) {
        expect(model::boardMount(*board) == model::BoardMount::Unknown && !model::busPosition(*board),
               "an imported board has no mount and no bus position");
    }
    const Value before = runtime::ioBoardsDocument(game);
    for (Component& board : game.components()) {
        if (board.kind == ComponentKind::Board) {
            board.fields.set("mount", Value::plain("playfield"));
            board.fields.set("busPosition", Value::integer(1));
            board.fields.set("underside", model::undersideValue({0.5, 0.5, 90}));
        }
    }
    setMaster(game, "usb", "termination");
    game.game().fields.find("rs485")->set("masterMount", Value::plain("backbox"));
    game.game().fields.find("rs485")->set("masterPlace", model::undersideValue({0.5, 0.5, 0}));
    game.game().fields.find("rs485")->set("route", *model::withBusRoute(game, "x", "y", {{1, 2}}));
    Value cabinetFields = Value::map();
    cabinetFields.set("width", Value::integer(600));
    game.game().fields.set("cabinetSize", std::move(cabinetFields));
    Value sizeFields = Value::map();
    sizeFields.set("width", Value::integer(500));
    game.game().fields.set("playfieldSize", std::move(sizeFields));
    std::string where;
    expect(test::sameDocument(runtime::ioBoardsDocument(game), before, &where),
           "mount, bus position, placement, master and size stay in the project: " + where);
    expect(model::isAuthoringKey(ComponentKind::Board, "mount") &&
               model::isAuthoringKey(ComponentKind::Board, "busPosition") &&
               model::isAuthoringKey(ComponentKind::Board, "underside"),
           "authoring keys of a board");
}

} // namespace

// A field that applies only for another's value (model::fieldShown()).
void testShownFields()
{
    const model::FieldSpec* resistors = model::fieldSpec(ComponentKind::Game, "rs485.adapterResistors");
    Value fields = Value::map();
    expect(resistors && !model::fieldShown(*resistors, fields), "no adapter's resistors without a master");
    Value rs485 = Value::map();
    rs485.set("master", Value::plain("usb"));
    fields.set("rs485", rs485);
    expect(model::fieldShown(*resistors, fields), "with a USB adapter");
    expect(model::showsOtherFields(ComponentKind::Game, "rs485.master") &&
               !model::showsOtherFields(ComponentKind::Game, "rs485.adapterResistors"),
           "the master shows the resistors");

    const model::FieldSpec* slow = model::fieldSpec(ComponentKind::Board, "slowSwitches");
    Value board = Value::map();
    expect(model::fieldShown(*slow, board), "a board polled when automatic");
    board.set("pollEvents", Value::plain("false"));
    expect(!model::fieldShown(*slow, board), "no polling's settings on a board nothing polls");
    board.set("virtual", Value::boolean(true));
    expect(!model::fieldShown(*model::fieldSpec(ComponentKind::Board, "busPosition"), board),
           "a virtual board has no place on the bus");

    const model::FieldSpec* altSound = model::fieldSpec(ComponentKind::Variant, "ini.Game.AltSoundHardware");
    Value variant = Value::map();
    Value ini = Value::map();
    Value gameSection = Value::map();
    gameSection.set("Engine", Value::string("pinmame"));
    ini.set("Game", gameSection);
    variant.set("ini", ini);
    expect(!model::fieldShown(*altSound, variant), "AltSound hardware is the ROM's to say");
    gameSection.set("Engine", Value::string("script"));
    ini.set("Game", gameSection);
    variant.set("ini", ini);
    expect(model::fieldShown(*altSound, variant), "and the custom game's without one");

    const model::FieldSpec* trigger = model::fieldSpec(ComponentKind::LedEffect, "simpleTrigger.number");
    Value effect = Value::map();
    expect(!model::fieldShown(*trigger, effect), "a trigger's number only with its source");
}

void testSuggestedMount()
{
    model::Game game;
    auto named = [&game](const char* name) -> const Component& {
        Value fields = Value::map();
        fields.set("description", Value::string(name));
        return game.add(ComponentKind::Board, std::move(fields));
    };
    expect(model::suggestedMount(named("Playfield 2")) == model::BoardMount::Playfield &&
               model::suggestedMount(named("Cabinet 1")) == model::BoardMount::Cabinet &&
               model::suggestedMount(named("Head")) == model::BoardMount::Backbox &&
               model::suggestedMount(named("Board 7")) == model::BoardMount::Unknown,
           "a board's likely mount by its name");
    expect(model::mountValue(model::BoardMount::Cabinet) == "cabinet" &&
               model::mountValue(model::BoardMount::Unknown).empty(),
           "and its field's value");
}

void runBoardHardwareTests()
{
    testSuggestedMount();
    testShownFields();
    testHardware();
    testPlacement();
    testAreas();
    testBusNotes();
    testNotInTheGameFolder();
}
