// The playfield picture and the devices' positions from a VPX table (vpx/TableImport.h).

#include "TestSupport.h"

#include <cmath>
#include <fstream>

#include "io/Yaml.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "edit/History.h"
#include "model/Schema.h"
#include "validate/Validation.h"
#include "vpx/TableImport.h"

using namespace ppucconfig;
using value::Value;
using test::expect;

namespace {

namespace fs = std::filesystem;

bool near(double a, double b)
{
    return std::fabs(a - b) < 0.001;
}

const vpx::TableDevice* deviceOf(const std::vector<vpx::TableDevice>& devices, vpx::DeviceKind kind,
                                 int number)
{
    for (const vpx::TableDevice& device : devices) {
        if (device.kind == kind && device.number == number) {
            return &device;
        }
    }
    return nullptr;
}

vpx::ScriptedPart part(const std::string& name, const std::string& type, double x, double y,
                       int interval = 0)
{
    return {{name, type, {x, y}}, interval};
}

void scriptTests()
{
    using vpx::DeviceKind;
    const std::vector<vpx::ScriptedPart> parts = {
        part("l11", "light", 0.1, 0.1),
        part("l62", "light", 0.2, 0.6),
        part("l62a", "light", 0.9, 0.9),     // a bulb elsewhere: l62 alone is the insert
        part("l84a", "light", 0.4, 0.4),     // only a suffixed one: it is the lamp
        part("Light12", "light", 0.3, 0.3),
        part("insertX", "light", 0.5, 0.5),  // Set Lights(13) names it
        part("l121a", "light", 0.6, 0.8),    // flasher 21's lights, through Multi121
        part("l121b", "light", 0.8, 0.8),
        part("Flasherflash3", "flasher", 0.7, 0.9),
        part("domesmall2", "primitive", 0.1, 0.5),
        part("sw15", "trigger", 0.94, 0.12),
        part("sw15wire", "primitive", 0.94, 0.12),
        part("Standup27", "hittarget", 0.5, 0.7),
        part("Bumper63", "bumper", 0.4, 0.8),
        part("LeftSlingshot", "surface", 0.2, 0.2),
        part("WarehousePopper", "kicker", 0.3, 0.9),
        part("s99", "spinner", 0.5, 0.5),
        part("sol5", "gate", 0.6, 0.6),
        part("m1", "light", 0.1, 0.9, 77),   // vpmMapLights: lamp 77
    };
    const std::string script =
        "Option Explicit\r\n"
        "' Set Lights(11) = nothing (a comment)\r\n"
        "Set Lights(13) = insertX\r\n"
        "vpmMapLights AllLamps\r\n"
        "SolCallback(4) = \"WarehousePopper.SolOut\"\r\n"
        "SolCallback(17) = \"FlashOrange1\" ' a dome\r\n"
        "SolCallback(21) = \"Multi121\"\r\n"
        "SolCallBack(22) = \"FlashBlue3\"\r\n"
        "Sub FlashOrange1(flstate)\r\n  domesmall2.Image = \"on\"\r\nEnd Sub\r\n"
        "Sub Multi121(Enabled)\r\n  l121a.State = 1 : l121b.State = 1\r\nEnd Sub\r\n"
        "Sub FlashBlue3(flstate)\r\n  FlasherFlash3_Timer\r\nEnd Sub\r\n"
        "Sub sw15_Hit:Controller.Switch(15) = 1:sw15wire.RotX = 15:End Sub\r\n"
        "Sub sw15_UnHit:Controller.Switch(15) = 0:End Sub\r\n"
        "Sub Standup27_Hit:TargetBouncer Activeball, 1:vpmTimer.pulseSw 27:End Sub\r\n"
        "Sub Bumper63_Hit\r\n\tvpmTimer.PulseSw(63)\r\nEnd Sub\r\n"
        "Private Sub LeftSlingshot_Slingshot\r\n  vpmTimer.PulseSw 51 _\r\n  \r\nEnd Sub\r\n";
    const std::vector<vpx::TableDevice> devices =
        vpx::findDevices(parts, script, {{"alllamps", {"m1"}}});

    const vpx::TableDevice* lamp62 = deviceOf(devices, DeviceKind::Lamp, 62);
    expect(lamp62 && lamp62->parts == std::vector<std::string>{"l62"} && near(lamp62->position.x, 0.2),
           "l62 is lamp 62, without the suffixed l62a");
    const vpx::TableDevice* lamp84 = deviceOf(devices, DeviceKind::Lamp, 84);
    expect(lamp84 && lamp84->parts == std::vector<std::string>{"l84a"}, "l84a alone is lamp 84");
    expect(deviceOf(devices, DeviceKind::Lamp, 12) != nullptr, "Light12 is lamp 12");
    const vpx::TableDevice* lamp13 = deviceOf(devices, DeviceKind::Lamp, 13);
    expect(lamp13 && lamp13->fromScript && lamp13->parts == std::vector<std::string>{"insertX"},
           "Set Lights(13) = insertX");
    expect(deviceOf(devices, DeviceKind::Lamp, 77) != nullptr, "vpmMapLights takes the timer interval");
    expect(deviceOf(devices, DeviceKind::Lamp, 121) == nullptr, "a flasher's lights are no lamp");

    const vpx::TableDevice* flasher21 = deviceOf(devices, DeviceKind::Flasher, 21);
    expect(flasher21 && flasher21->parts.size() == 2 && near(flasher21->position.x, 0.7) &&
               near(flasher21->position.y, 0.8),
           "Multi121's lights are flasher 21, at their middle");
    const vpx::TableDevice* flasher22 = deviceOf(devices, DeviceKind::Flasher, 22);
    expect(flasher22 && flasher22->parts == std::vector<std::string>{"Flasherflash3"},
           "a part's event names the part: FlasherFlash3_Timer");
    const vpx::TableDevice* flasher17 = deviceOf(devices, DeviceKind::Flasher, 17);
    expect(flasher17 && flasher17->parts == std::vector<std::string>{"domesmall2"},
           "without lights, the dome primitive is the flasher");
    const vpx::TableDevice* coil4 = deviceOf(devices, DeviceKind::Coil, 4);
    expect(coil4 && coil4->parts == std::vector<std::string>{"WarehousePopper"}, "Part.SolOut is the coil");
    expect(deviceOf(devices, DeviceKind::Coil, 5) != nullptr, "a gate called sol5 is coil 5");

    const vpx::TableDevice* switch15 = deviceOf(devices, DeviceKind::Switch, 15);
    expect(switch15 && switch15->parts == std::vector<std::string>{"sw15"}, "sw15's handler, not its wire");
    expect(deviceOf(devices, DeviceKind::Switch, 27) != nullptr, "Standup27 pulses switch 27");
    expect(deviceOf(devices, DeviceKind::Switch, 63) != nullptr, "PulseSw(63) in parentheses");
    expect(deviceOf(devices, DeviceKind::Switch, 51) != nullptr, "a slingshot's switch, continued line");
    expect(deviceOf(devices, DeviceKind::Switch, 99) != nullptr, "a spinner called s99 by its name");
    expect(deviceOf(devices, DeviceKind::Lamp, 11) != nullptr, "l11 by its name, the comment ignored");
}

void writeFile(const fs::path& path, const std::string& text)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

void folderTests()
{
    const fs::path folder = fs::temp_directory_path() / "ppuc-config-table-import";
    fs::remove_all(folder);
    writeFile(folder / "table.json",
              "{\"$type\": \"table\", \"left\": 0.0, \"top\": 0.0, \"right\": 1000.0, "
              "\"bottom\": 2000.0, \"image\": \"PF Art\"}");
    writeFile(folder / "images" / "PF Art.json", "{\"$type\": \"image\"}");
    writeFile(folder / "images" / "pf art.png", "png");
    writeFile(folder / "parts" / "l62.json",
              "{\"$type\": \"light\", \"center\": {\"x\": 250.0, \"y\": 500.0}, "
              "\"timer_interval\": 100, \"desktop_backdrop\": false}");
    writeFile(folder / "parts" / "l70.json",
              "{\"$type\": \"light\", \"center\": {\"x\": 250.0, \"y\": 500.0}, "
              "\"desktop_backdrop\": true}");
    writeFile(folder / "parts" / "l71.json",
              "{\"$type\": \"light\", \"center\": {\"x\": 2500.0, \"y\": 500.0}}");
    writeFile(folder / "parts" / "Insert9.json",
              "{\"$type\": \"light\", \"center\": {\"x\": 10.0, \"y\": 10.0}}");
    writeFile(folder / "parts" / "sw15.json",
              "{\"$type\": \"hittarget\", \"position\": {\"x\": 900.0, \"y\": 1800.0, \"z\": 0}}");
    writeFile(folder / "parts" / "Flasher1.json",
              "{\"$type\": \"flasher\", \"dragpoints\": [{\"center\": {\"x\": 100.0, \"y\": 100.0}}, "
              "{\"center\": {\"x\": 300.0, \"y\": 300.0}}]}");
    // An insert: a light with the playfield's picture, its outline its drag points.
    writeFile(folder / "parts" / "l63.json",
              "{\"$type\": \"light\", \"center\": {\"x\": 500.0, \"y\": 1000.0}, "
              "\"image\": \"pf art\", \"dragpoints\": [{\"center\": {\"x\": 480.0, \"y\": 980.0}}, "
              "{\"center\": {\"x\": 520.0, \"y\": 980.0}}, {\"center\": {\"x\": 500.0, \"y\": 1020.0}}]}");
    writeFile(folder / "parts" / "Saucer.json",
              "{\"$type\": \"kicker\", \"center\": {\"x\": 100.0, \"y\": 1000.0}, \"radius\": 25.0, "
              "\"surface\": \"\"}");
    writeFile(folder / "parts" / "Drain.json",
              "{\"$type\": \"kicker\", \"center\": {\"x\": 500.0, \"y\": 1990.0}, \"radius\": 25.0}");
    writeFile(folder / "parts" / "PopperBehindWall.json",
              "{\"$type\": \"kicker\", \"center\": {\"x\": 700.0, \"y\": 500.0}, \"radius\": 28.0, "
              "\"surface\": \"PopperWall\"}");
    writeFile(folder / "parts" / "AutoKicker.json",
              "{\"$type\": \"kicker\", \"center\": {\"x\": 950.0, \"y\": 1900.0}, \"radius\": 25.0}");
    writeFile(folder / "script.vbs", "Sub Nothing\r\nEnd Sub\r\n");

    text::Message error;
    const std::optional<vpx::UnpackedTable> table = vpx::readUnpackedTable(folder, &error);
    expect(table.has_value(), "the unpacked table reads: " + text::render(error));
    expect(table->image == folder / "images" / "pf art.png", "the picture is found, case aside");
    const vpx::TableDevice* lamp = deviceOf(table->devices, vpx::DeviceKind::Lamp, 62);
    expect(lamp && near(lamp->position.x, 0.25) && near(lamp->position.y, 0.75),
           "a position is a fraction, y from the flipper end");
    expect(!deviceOf(table->devices, vpx::DeviceKind::Lamp, 70), "a backdrop light is left out");
    expect(!deviceOf(table->devices, vpx::DeviceKind::Lamp, 71), "a light off the table is left out");
    expect(table->unassignedLights == std::vector<std::string>{"Insert9"},
           "a light without a number is said");
    expect(table->inserts.size() == 1 && table->inserts[0].size() == 3 &&
               near(table->inserts[0][0].x, 0.48) && near(table->inserts[0][0].y, 0.51),
           "the insert's outline, as playfield positions; a GI light is none");
    expect(table->holes.size() == 3, "the kickers are holes, the drain and a popper behind a wall "
                                     "too, the autoplunger not: " + std::to_string(table->holes.size()));
    bool saucer = false;
    for (const vpx::UnpackedTable::Hole& hole : table->holes) {
        saucer = saucer || (near(hole.centre.x, 0.1) && near(hole.centre.y, 0.5) && near(hole.radius, 0.025));
    }
    expect(saucer, "a hole at its centre, its radius a fraction of the width");
    expect(vpx::undersidePicture(runtime::kPlayfieldPicture) == "project/media/underside/playfield.png" &&
               vpx::undersidePicture(runtime::variantFilesPrefix("v1") + runtime::kPlayfieldPicture) ==
                   "project/media/underside/v1.png" &&
               vpx::undersidePicture("project/media/locations/switches.png").empty(),
           "the playfield from below is the project's, by whose playfield it is");
    const vpx::TableDevice* target = deviceOf(table->devices, vpx::DeviceKind::Switch, 15);
    expect(target && near(target->position.x, 0.9) && near(target->position.y, 0.1),
           "a target's position");
    const vpx::TableDevice* flasher = deviceOf(table->devices, vpx::DeviceKind::Flasher, 1);
    expect(flasher && near(flasher->position.x, 0.2) && near(flasher->position.y, 0.9),
           "a flasher at the middle of its drag points");

    // Matching: a lamp of two LEDs is two placements; a switch nothing has is unmatched.
    model::Game game;
    value::Value led = value::Value::map();
    led.set("ledRole", value::Value::string("lamp"));
    led.set("number", value::Value::integer(62));
    game.add(model::ComponentKind::Led, led);
    game.add(model::ComponentKind::Led, led);
    value::Value gi = led;
    gi.set("ledRole", value::Value::string("gi"));
    game.add(model::ComponentKind::Led, gi);
    value::Value flasherOutput = value::Value::map();
    flasherOutput.set("type", value::Value::string("flasher"));
    flasherOutput.set("number", value::Value::integer(1));
    flasherOutput.set("playfield", wizard::positionToValue({0.5, 0.5}));
    game.add(model::ComponentKind::Output, flasherOutput);
    const std::vector<vpx::Placement> placements = vpx::placements(game, *table);
    expect(placements.size() == 3, "two LEDs of lamp 62 and flasher 1: " +
                                       std::to_string(placements.size()));
    expect(placements[2].kind == vpx::DeviceKind::Flasher && placements[2].current &&
               near(placements[2].current->x, 0.5),
           "the flasher's current position");
    const std::vector<vpx::TableDevice> left = vpx::unmatched(game, *table);
    expect(left.size() == 2 && left[0].kind == vpx::DeviceKind::Switch && left[1].kind == vpx::DeviceKind::Lamp &&
               left[1].number == 63,
           "switch 15 and the insert's lamp 63 are unmatched");

    // The generator: playfield/playfield.yaml only beside a playfield picture.
    expect(runtime::playfieldDocument(game).isNull(), "no picture, no playfield.yaml");
    model::Asset picture;
    picture.path = runtime::kPlayfieldPicture;
    picture.bytes = std::make_shared<const std::string>("png");
    game.assets().push_back(picture);
    const value::Value document = runtime::playfieldDocument(game);
    const value::Value* flashers = document.find("flashers");
    expect(flashers && flashers->isList() && flashers->items().size() == 1 &&
               flashers->items()[0].find("number")->toInteger() == 1 &&
               near(flashers->items()[0].find("x")->toDouble().value_or(0), 0.5),
           "the flasher's position:\n" + io::writeYaml(document));
    expect(!document.find("lamps"), "the LEDs without a position are left out");
    expect(document.find("picture") && document.find("picture")->text() == "playfield.png",
           "the picture beside it");
    bool written = false;
    for (const runtime::GeneratedFile& file : runtime::generateRuntimePart(game).files) {
        written = written || file.path == runtime::kPlayfieldFile;
    }
    expect(written, "the game folder has playfield/playfield.yaml");

    // Imported again, the game folder gives the positions back and keeps no playfield.yaml.
    {
        const fs::path out = fs::temp_directory_path() / "ppuc-config-playfield-roundtrip";
        fs::remove_all(out);
        for (const runtime::GeneratedFile& file : runtime::generateRuntimePart(game).files) {
            writeFile(out / file.path, file.bytes);
        }
        writeFile(out / runtime::kPlayfieldPicture, "png");
        const runtime::ImportResult imported = runtime::importGameFolder(out);
        expect(imported.game.has_value(), "the game folder imports");
        bool placed = false;
        for (const model::Component& component : imported.game->components()) {
            const value::Value* position = component.fields.find("playfield");
            placed = placed || (component.kind == model::ComponentKind::Output && position &&
                                near(position->find("x")->toDouble().value_or(0), 0.5));
        }
        expect(placed, "the flasher's position back from playfield.yaml");
        expect(std::none_of(imported.game->assets().begin(), imported.game->assets().end(),
                            [](const model::Asset& asset) { return asset.path == runtime::kPlayfieldFile; }),
               "playfield.yaml is not kept as a file");
        fs::remove_all(out);
    }

    // A variant's own picture is the one in its game folder.
    const std::string variantId =
        game.add(model::ComponentKind::Variant, value::Value::map()).id;
    model::Asset own = picture;
    own.path = runtime::variantFilesPrefix(variantId) + runtime::kPlayfieldPicture;
    own.bytes = std::make_shared<const std::string>("variant png");
    game.assets().push_back(own);
    const model::Game resolved = runtime::resolveVariant(game, variantId);
    int pictures = 0;
    for (const model::Asset& asset : resolved.assets()) {
        if (asset.path == runtime::kPlayfieldPicture) {
            ++pictures;
            expect(*asset.bytes == "variant png", "the variant's picture over the machine's");
        }
    }
    expect(pictures == 1, "one playfield picture in the variant's game folder");

    expect(vpx::isPlayfieldPicture("playfield/playfield.png"), "the machine's picture");
    expect(vpx::isPlayfieldPicture("project/media/variants/abc/playfield/playfield.png"),
           "a variant's picture");
    expect(!vpx::isPlayfieldPicture("project/media/locations/lamps.png"), "a location page is not");
    fs::remove_all(folder);
}

// The table's devices the game has not: named after the table, of the kind the game would have,
// created on no board, the coils without a guessed pulse bound.
void createTests()
{
    using vpx::DeviceKind;
    auto named = [](DeviceKind kind, int number, const std::string& name, std::vector<std::string> types = {}) {
        vpx::TableDevice device{kind, number, {name}, {0.5, 0.5}, true};
        device.name = name;
        device.partTypes = std::move(types);
        return vpx::deviceDescription(device);
    };
    expect(named(DeviceKind::Coil, 4, "SolTrough") == "Trough", "SolTrough -> Trough");
    expect(named(DeviceKind::Switch, 15, "sw15") == "Switch 15", "sw15 -> Switch 15");
    expect(named(DeviceKind::Switch, 61, "LeftSlingshot") == "Left Slingshot", "CamelCase split");
    expect(named(DeviceKind::Switch, 36, "sw36_RampEntry") == "Ramp Entry", "prefix, number, underscore");
    expect(named(DeviceKind::Coil, 7, "VUKKicker") == "VUK Kicker", "an abbreviation kept");
    expect(named(DeviceKind::Lamp, 62, "l62a") == "Lamp 62", "a lamp's suffix is no name");
    expect(named(DeviceKind::Coil, 5, "sol5", {"gate"}) == "Gate", "a coil by its part");
    expect(named(DeviceKind::Coil, 9, "sol9", {"bumper"}) == "Jet Bumper", "a bumper is a jet");
    expect(named(DeviceKind::Flasher, 17, "FlashOrange1") == "Flash Orange", "a flasher's callback");

    // The callback's name as the script spells it.
    const std::vector<vpx::ScriptedPart> parts = {
        part("TroughKicker", "kicker", 0.5, 0.05), part("sw15", "trigger", 0.94, 0.12),
        part("Motor1", "kicker", 0.3, 0.3), part("l62", "light", 0.2, 0.6),
    };
    const std::string script = "SolCallback(1) = \"SolTrough\"\r\n"
                               "Sub SolTrough(Enabled)\r\n  TroughKicker.Kick 0, 30\r\nEnd Sub\r\n"
                               "SolCallback(3) = \"Motor1.SolOut\"\r\n"
                               "Sub sw15_Hit:Controller.Switch(15) = 1:End Sub\r\n";
    vpx::UnpackedTable table;
    table.devices = vpx::findDevices(parts, script);
    const vpx::TableDevice* trough = deviceOf(table.devices, DeviceKind::Coil, 1);
    expect(trough && trough->name == "SolTrough" && trough->partTypes == std::vector<std::string>{"kicker"},
           "the coil's callback name and its part's type");

    // In a game with none of them: switches, lamps as outputs, the coils by their names.
    model::Game game;
    std::vector<vpx::NewDevice> created = vpx::newDevices(game, table);
    auto find = [&](DeviceKind kind, int number) -> const vpx::NewDevice* {
        for (const vpx::NewDevice& d : created) {
            if (d.device.kind == kind && d.device.number == number) {
                return &d;
            }
        }
        return nullptr;
    };
    expect(created.size() == 4 && find(DeviceKind::Switch, 15)->component == model::ComponentKind::Switch &&
               find(DeviceKind::Lamp, 62)->component == model::ComponentKind::Output &&
               find(DeviceKind::Lamp, 62)->type == "lamp" && find(DeviceKind::Coil, 1)->type == "coil" &&
               find(DeviceKind::Coil, 1)->description == "Trough" && find(DeviceKind::Coil, 3)->type == "motor",
           "switches, a lamp as an output, a coil and a motor");
    std::vector<std::string> ids;
    edit::History history;
    history.apply(game, vpx::createDevices(game, created, &ids));
    expect(ids.size() == 4 && game.find(ids[0]), "created in one step");
    const model::Component* coil = nullptr;
    const model::Component* sw = nullptr;
    for (const std::string& id : ids) {
        const model::Component* c = game.find(id);
        if (c->kind == model::ComponentKind::Output && model::textField(c->fields, "description") == "Trough") {
            coil = c;
        }
        if (c->kind == model::ComponentKind::Switch) {
            sw = c;
        }
    }
    expect(coil && model::intField(coil->fields, "number") == 1 && model::intField(coil->fields, "maxPulseTime") == 0 &&
               !coil->fields.find("board") && model::fieldAt(coil->fields, "playfield.x") &&
               model::fieldAt(coil->fields, "playfield.x")->text() == "0.5",
           "the coil: its number and position, no board, no pulse bound");
    expect(sw && model::textField(sw->fields, "description") == "Switch 15" &&
               model::fieldAt(sw->fields, "playfield.x")->text() == "0.94",
           "the switch: its number, name and position");
    bool noBoard = false;
    bool unbounded = false;
    for (const validate::Issue& issue : validate::validate(game)) {
        noBoard = noBoard || (issue.componentId == sw->id && issue.severity == validate::Severity::Error);
        unbounded = unbounded || (issue.componentId == coil->id && issue.field == "maxPulseTime" &&
                                  issue.severity == validate::Severity::Error);
    }
    expect(noBoard && unbounded, "validation says what they still need: a board, a coil's bound");
    history.undo(game);
    expect(game.ofKind(model::ComponentKind::Switch).empty() && game.ofKind(model::ComponentKind::Output).empty(),
           "undone in one step");

    // With a switch matrix, a switch goes into it.
    Value matrix = Value::map();
    matrix.set("description", Value::string("Switch Matrix"));
    const std::string matrixId = game.add(model::ComponentKind::SwitchMatrix, matrix).id;
    created = vpx::newDevices(game, table);
    expect(find(DeviceKind::Switch, 15)->component == model::ComponentKind::MatrixSwitch &&
               find(DeviceKind::Switch, 15)->parentId == matrixId,
           "a switch of the matrix when the game has one");
}

// The GI: strings from the script's Select Case on the WPC GI number, bulbs and their glow as one,
// effects told apart, and the game's GI LEDs given the bulbs.
void giTests()
{
    auto light = [](const std::string& name, double x, double y, double radius = 110) {
        vpx::ScriptedPart p = part(name, "light", x, y);
        p.radius = radius;
        return p;
    };
    const std::vector<vpx::ScriptedPart> parts = {
        light("gi1", 0.10, 0.10), light("Gi28", 0.101, 0.101, 200), light("gi2", 0.30, 0.10),
        light("Glow", 0.50, 0.50, 400), light("gi8", 0.10, 0.60), light("gi9", 0.90, 0.60),
        light("gi50", 0.70, 0.90), light("l62", 0.40, 0.40),
    };
    const std::string script =
        "Set GiCallback2 = GetRef(\"UpdateGI\")\n"
        "Sub UpdateGI(no, step)\n"
        "    Select Case no\n"
        "        'Bottom String\n"
        "        Case 4\n"
        "            For each xx in GIString1:xx.IntensityScale = step:next\n"
        "        Case 1\n"
        "            For each xx in GIString2:xx.IntensityScale = step:next\n"
        "        Case Else\n"
        "            For each xx in Others:xx.State = 0:next\n"
        "    End Select\n"
        "End Sub\n"
        "Select Case ch(ii, 0)\n"
        "    Case 0: For Each xx In GIString3: LampColourLight xx, 1: Next\n"
        "End Select\n";
    const std::vector<std::pair<std::string, std::vector<std::string>>> collections = {
        {"gistring1", {"gi1", "Gi28", "gi2", "Glow"}},
        {"gistring2", {"gi8"}},
        {"gistring3", {"gi9"}},
        {"others", {"l62"}},
    };
    const auto numbers = vpx::giStringsOfScript(script, {"gistring1", "gistring2", "gistring3", "others"});
    expect(numbers.size() == 3 && numbers[0] == std::pair<std::string, int>{"gistring1", 4} &&
               numbers[1] == std::pair<std::string, int>{"gistring2", 1} &&
               numbers[2] == std::pair<std::string, int>{"gistring3", 0},
           "the WPC GI number of each string from the script's Select Case, not Case Else");
    const std::vector<vpx::GiGroup> gi = vpx::findGi(parts, script, collections);
    expect(gi.size() == 4 && gi[0].wpc == 0 && gi[1].wpc == 1 && gi[2].wpc == 4 && !gi[3].wpc,
           "the strings by their number, the loose gi lights last");
    const vpx::GiGroup& bottom = gi[2];
    expect(bottom.bulbs.size() == 3 && bottom.bulbs[0].parts.size() == 2 && !bottom.bulbs[0].effect &&
               std::fabs(bottom.bulbs[0].position.x - 0.1005) < 1e-9 && !bottom.bulbs[1].effect &&
               bottom.bulbs[2].effect,
           "a bulb and its glow one bulb, a light of a wide reach an effect");
    expect(gi[3].bulbs.size() == 1 && gi[3].bulbs[0].parts[0] == "gi50", "gi50 in no string");

    // The game's GI LEDs of the bottom string (ppuc's 5): the one placed keeps the nearest
    // bulb, the others take the rest in order, by their place on the LED string.
    model::Game game;
    Value string = Value::map();
    string.set("description", Value::string("GI"));
    const std::string ledString = game.add(model::ComponentKind::LedString, string).id;
    std::vector<std::string> leds;
    for (int i = 0; i < 3; ++i) {
        Value fields = Value::map();
        fields.set("string", Value::string(ledString));
        fields.set("ledRole", Value::string("gi"));
        fields.set("number", Value::integer(5));
        fields.set("ledNumber", Value::integer(10 - i));
        if (i == 0) {
            fields.set("playfield", wizard::positionToValue({0.29, 0.11}));
        }
        leds.push_back(game.add(model::ComponentKind::Led, fields).id);
    }
    Value other = Value::map();
    other.set("ledRole", Value::string("gi"));
    other.set("number", Value::integer(2));
    game.add(model::ComponentKind::Led, other);
    const std::vector<vpx::GiPlacement> placed =
        vpx::giPlacements(game, 5, {{0.10, 0.10}, {0.30, 0.10}});
    expect(placed.size() == 2 && placed[0].componentId == leds[2] && placed[0].bulb == 0 &&
               placed[1].componentId == leds[0] && placed[1].bulb == 1 && placed[1].current,
           "the placed LED keeps its bulb, the first on the string takes the next");
}

// Dirty Harry's table as it is kept unpacked in its repository, when it is checked out beside.
void stackTableTests()
{
    const fs::path folder = fs::path(PPUC_CONFIG_STACK_DIR) / "PPUC_Game_Dirty_Harry" / "vpx" / "table";
    if (!fs::exists(folder / "table.json")) {
        return;
    }
    const std::optional<vpx::UnpackedTable> table = vpx::readUnpackedTable(folder);
    expect(table.has_value(), "Dirty Harry's table reads");
    const vpx::TableDevice* lamp = deviceOf(table->devices, vpx::DeviceKind::Lamp, 62);
    expect(lamp && std::fabs(lamp->position.x - 0.16) < 0.01 && std::fabs(lamp->position.y - 0.60) < 0.01,
           "Dirty Harry's lamp 62");
    const vpx::TableDevice* shooter = deviceOf(table->devices, vpx::DeviceKind::Switch, 15);
    expect(shooter && std::fabs(shooter->position.x - 0.94) < 0.01, "Dirty Harry's shooter lane");
    expect(deviceOf(table->devices, vpx::DeviceKind::Flasher, 21) != nullptr, "Dirty Harry's flasher 21");
    expect(deviceOf(table->devices, vpx::DeviceKind::Switch, 27) != nullptr, "Dirty Harry's standup 27");
    // Its GI: three strings the script switches, WPC 0 (right), 1 (left) and 4 (bottom).
    expect(table->gi.size() >= 3 && table->gi[0].wpc == 0 && table->gi[1].wpc == 1 && table->gi[2].wpc == 4 &&
               table->gi[0].name == "gistring3" && table->gi[2].bulbs.size() >= 10,
           "Dirty Harry's GI strings: " + std::to_string(table->gi.size()));
}

} // namespace

void runTableImportTests()
{
    scriptTests();
    createTests();
    giTests();
    folderTests();
    stackTableTests();
}
