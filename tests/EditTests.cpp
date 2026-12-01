// Edit commands, undo and the checks, on the minimal game folder.

#include "TestSupport.h"
#include "edit/History.h"
#include "model/Schema.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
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
                const bool known = model::referenceKey(info.kind, spec.key) != nullptr ||
                                   info.kind == ComponentKind::Game;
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

void runEditTests()
{
    testSchema();
    testUndoRedoAndMerge();
    testAddComponent();
    testRemoveComponent();
    testChecks();
    testMatrixChecks();
}
