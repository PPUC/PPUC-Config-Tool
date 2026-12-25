// The boards on the bus (bus/): ppuc-bus's lines read and written, and the boards found against
// the project's (docs/BOARDS.md).

#include <string>

#include "TestSupport.h"
#include "bus/BoardComparison.h"
#include "bus/BusProtocol.h"
#include "model/Game.h"
#include "runtime/GameFolderImport.h"

using namespace ppucconfig;
using test::expect;

namespace {

model::Game minimal()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    return std::move(*imported.game);
}

bus::BoardReport board(int address, const std::string& type, const std::string& firmware)
{
    bus::BoardReport r;
    r.board = address;
    r.responded = true;
    r.type = type;
    r.firmware = firmware;
    return r;
}

std::string idOfBoard(const model::Game& game, int number)
{
    for (const model::Component* b : game.ofKind(model::ComponentKind::Board)) {
        if (model::intField(b->fields, "number") == number) {
            return b->id;
        }
    }
    test::fail("no board " + std::to_string(number));
}

void testLines()
{
    const auto scan = bus::parseEvent(
        R"({"ev":"board","id":1,"board":1,"responded":true,"type":"IO_16_8_1","firmware":"0.5.12","buildId":"1a2b3c4d","capabilities":3,"adminProtocol":"1.0","validated":true})");
    expect(scan && scan->ev == "board" && scan->id == 1, "a board line");
    const bus::BoardReport r = bus::boardReport(*scan);
    expect(r.board == 1 && r.responded && r.type == "IO_16_8_1" && r.firmware == "0.5.12" &&
               r.buildId == "1a2b3c4d" && r.capabilities == 3 && r.validated,
        "what the board said");
    expect(!bus::parseEvent("PPUC: board 1 last started").has_value(), "a log line is no event");
    expect(!bus::parseEvent(R"({"cmd":"scan"})").has_value(), "a command is no event");

    const auto stats = bus::parseEvent(
        R"({"ev":"stats","id":2,"board":2,"responded":true,"rxFrames":99,"rxCrcFail":1,"txFrames":3,"selected":0,"powerOn":true,"coinDoorClosed":false,"resetCause":5,"lastStart":"firmware update"})");
    const bus::BoardStats s = bus::boardStats(*stats);
    expect(s.board == 2 && s.powerOn && !s.coinDoorClosed && s.resetCause == 5 &&
               s.lastStart == "firmware update" && s.rxCrcFail == 1,
        "a board's counters and gate");

    const auto diagnostics = bus::parseEvent(
        R"({"ev":"diagnostics","id":3,"board":0,"responded":true,"fields":{"loopMaxUs":2113,"safeOffs":0}})");
    const bus::BoardDiagnostics d = bus::boardDiagnostics(*diagnostics);
    expect(d.fields.size() == 2 && d.fields[0].first == "loopMaxUs" && d.fields[0].second == 2113,
        "named diagnostics in their order");

    const auto plan = bus::parseEvent(
        R"({"ev":"plan","id":4,"board":1,"decision":"boardNewer","from":"0.5.12","fromBuild":"","to":"0.5.10","toBuild":"","image":"/f/IO_16_8_1-0.5.10.uf2"})");
    const bus::PlanEntry p = bus::planEntry(*plan);
    expect(p.decision == "boardNewer" && p.from == "0.5.12" && p.to == "0.5.10" &&
               p.image == "/f/IO_16_8_1-0.5.10.uf2",
        "a plan entry");

    const auto benchLine = bus::parseEvent(
        R"({"ev":"bench","id":5,"coils":[{"ev":"coil","number":7,"board":1,"port":19,"description":"Outhole \"Kicker\"","pulseMs":100}],"switches":[{"ev":"switch","number":11,"board":1,"port":3,"description":"START","closed":true}],"lamps":[],"maxPulseMs":100})");
    const bus::Bench b = bus::bench(*benchLine);
    expect(b.coils.size() == 1 && b.coils[0].number == 7 && b.coils[0].pulseMs == 100 &&
               b.coils[0].description == "Outhole \"Kicker\"",
        "the bench's coils");
    expect(b.switches.size() == 1 && b.switches[0].closed && b.maxPulseMs == 100,
        "the bench's switches");

    expect(bus::command("scan", 7) == R"({"cmd":"scan","id":7})", "a command without arguments");
    expect(bus::command("update", 8,
               {bus::arg("board", 1), bus::arg("image", "C:\\fw\\a \"b\".uf2"),
                   bus::flagArg("allowDowngrade", true)}) ==
               R"({"cmd":"update","id":8,"board":1,"image":"C:\\fw\\a \"b\".uf2","allowDowngrade":true})",
        "a command with escaped arguments");
    const auto back = bus::parseEvent(bus::command("x", 1, {bus::arg("ev", "y"),
        bus::arg("path", "a\\b\"c")}));
    expect(back && back->text("path") == "a\\b\"c", "a command reads back as JSON");

    expect(bus::firmwareOrdinal("0.5.12") == ((5u << 8) | 12u), "a version's ordinal");
    expect(bus::firmwareOrdinal("0.5") == 0 && bus::firmwareOrdinal("0.5.x") == 0 &&
               bus::firmwareOrdinal("") == 0 && bus::firmwareOrdinal("0.256.0") == 0,
        "no ordinal for what is no version");

    const auto name = bus::parseFirmwareName("IO_16_8_1-0.5.12+1a2b3c4d.uf2");
    expect(name && name->type == "IO_16_8_1" && name->version == "0.5.12" &&
               name->buildId == "1a2b3c4d",
        "a snapshot's file name");
    expect(!bus::parseFirmwareName("firmware.uf2") &&
               !bus::parseFirmwareName("IO_16_8_1-0.5.uf2") &&
               !bus::parseFirmwareName("IO_16_8_1-0.5.12.bin") &&
               !bus::parseFirmwareName("IO_16_8_1-0.5.12+xyz.uf2"),
        "names that say no type and version");
    const auto newest = bus::newestFirmware({"IO_16_8_1-0.5.9.uf2", "IO_16_8_1-0.5.12.uf2",
        "Opto_16-0.5.11.uf2", "README.md"});
    expect(newest.size() == 2 && newest.at("IO_16_8_1") == "0.5.12" &&
               newest.at("Opto_16") == "0.5.11",
        "the newest version per type");
}

void testCompare()
{
    model::Game game = minimal();
    const std::string one = idOfBoard(game, 1);
    const std::string two = idOfBoard(game, 2);
    const std::string six = idOfBoard(game, 6);

    // Board 1 as configured, board 2 silent, board 3 not in the project, board 6 virtual.
    bus::Comparison c = bus::compareBoards(game,
        {board(1, "IO_16_8_1", "0.5.12"), board(3, "Opto_16", "0.5.12")});
    expect(c.rows.size() == 4, "a row per configured or answering address");
    expect(c.rows[0].address == 1 && c.rows[0].state == bus::BoardState::Present &&
               c.rows[0].componentId == one,
        "board 1 present");
    expect(c.rows[1].state == bus::BoardState::Missing && c.rows[1].componentId == two,
        "board 2 missing");
    expect(c.rows[2].address == 3 && c.rows[2].state == bus::BoardState::NotConfigured &&
               c.rows[2].componentId.empty(),
        "board 3 not configured");
    expect(c.rows[3].state == bus::BoardState::Virtual, "board 6 virtual, and silent as it should");
    expect(c.issues.size() == 2, "two findings: the missing board and the unknown one");
    expect(c.issues[0].componentId == two && c.issues[0].severity == validate::Severity::Error,
        "the missing board, at its component");
    expect(c.issues[1].componentId == game.game().id, "the unknown board, at the game");

    c = bus::compareBoards(game, {board(1, "Opto_16", "0.5.12"), board(2, "IO_16_8_1", "0.5.12"),
                                     board(6, "IO_16_8_1", "0.5.12")});
    expect(c.rows[0].state == bus::BoardState::TypeDiffers, "another type than configured");
    expect(c.rows[2].state == bus::BoardState::VirtualAnswers, "something answers for board 6");
    expect(c.issues.size() == 2 && c.issues[0].componentId == one &&
               c.issues[0].message.find("Opto_16") != std::string::npos &&
               c.issues[1].componentId == six,
        "both are errors at their boards");

    // Older than what ppuc ships; too old for what the rules use.
    c = bus::compareBoards(game, {board(1, "IO_16_8_1", "0.5.8"), board(2, "IO_16_8_1", "0.5.12")},
        {{"IO_16_8_1", "0.5.12"}});
    expect(c.issues.size() == 1 && c.issues[0].severity == validate::Severity::Warning &&
               c.issues[0].componentId == one &&
               c.issues[0].message.find("0.5.12") != std::string::npos,
        "board 1 could be updated");
    model::Component& rule = game.add(model::ComponentKind::Rule, value::Value::map());
    rule.attachments["lua"] =
        "ppuc.setLampColor(12, 0xff0000)\nppuc.setGiProgram(1, {}, 'static', 0)";
    c = bus::compareBoards(game,
        {board(1, "IO_16_8_1", "0.5.10"), board(2, "IO_16_8_1", "0.5.12")});
    expect(c.issues.size() == 1 && c.issues[0].componentId == one &&
               c.issues[0].message.find("lamp colours") != std::string::npos &&
               c.issues[0].message.find("0.5.11") != std::string::npos,
        "lamp colours need 0.5.11; GI colours 0.5.9 are there");

    // An LED that mixes three lamps, on one board: only that board needs the firmware.
    game = minimal();
    const std::vector<const model::Component*> strings =
        game.ofKind(model::ComponentKind::LedString);
    expect(!strings.empty(), "the minimal game has an LED string");
    const model::Component* on = game.find(model::textField(strings.front()->fields, "board"));
    const std::string boardId = on->id;
    const int address = static_cast<int>(model::intField(on->fields, "number"));
    value::Value fields = value::Value::map();
    fields.set("string", value::Value::string(strings.front()->id));
    fields.set("ledRole", value::Value::string("lamp"));
    for (const char* key : {"red", "green", "blue"}) {
        fields.set(key, value::Value::integer(300));
    }
    game.add(model::ComponentKind::Led, std::move(fields));
    const auto scan = [address](const char* itsFirmware) {
        std::vector<bus::BoardReport> boards;
        for (const int number : {1, 2}) {
            boards.push_back(
                board(number, "IO_16_8_1", number == address ? itsFirmware : "0.5.15"));
        }
        return boards;
    };
    c = bus::compareBoards(game, scan("0.5.15"));
    expect(c.issues.size() == 1 && c.issues[0].componentId == boardId &&
               c.issues[0].message.find("0.5.16") != std::string::npos,
        "the board with the LED needs 0.5.16");
    expect(bus::compareBoards(game, scan("0.5.16")).issues.empty(),
        "the other board, with older firmware, does not");

    // With mixed colors the LED is an ordinary lamp to its board, and every board has to know the
    // color command.
    for (const model::Component* led : game.ofKind(model::ComponentKind::Led)) {
        if (led->fields.find("red")) {
            game.find(led->id)->fields.set("mixColors", value::Value::boolean(true));
        }
    }
    expect(bus::compareBoards(game, scan("0.5.15")).issues.empty(), "0.5.15 mixes colors");
    c = bus::compareBoards(game, scan("0.5.10"));
    expect(c.issues.size() == 1 && c.issues[0].message.find("0.5.11") != std::string::npos,
        "0.5.10 does not");
}

} // namespace

void runBusTests()
{
    testLines();
    testCompare();
}
