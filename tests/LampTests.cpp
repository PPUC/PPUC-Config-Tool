// LEDs that mix their color from three lamps (red, green, blue), and lamp numbers above 255, as a
// Stern SAM's LED boards have them: written as libppuc takes them, read back, checked and shown.

#include "TestSupport.h"

#include <cstdlib>
#include <fstream>
#include <iostream>

#include "edit/History.h"
#include "io/Yaml.h"
#include "model/Lamps.h"
#include "model/Platforms.h"
#include "model/Schema.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Wiring.h"
#include "validate/Validation.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
using validate::Severity;
using value::Value;

namespace {

void apply(model::Game& game, const edit::Command& command)
{
    edit::applyChanges(game, command, false);
}

std::string add(model::Game& game, ComponentKind kind, const std::string& parent)
{
    std::string id;
    apply(game, edit::addComponent(game, kind, parent, &id));
    expect(!id.empty(), "a part is added");
    return id;
}

void set(model::Game& game, const std::string& id, const char* key, Value value)
{
    apply(game, edit::setField(game, id, key, std::move(value)));
}

void clear(model::Game& game, const std::string& id, const char* key)
{
    apply(game, edit::setField(game, id, key, std::nullopt));
}

model::Game minimalGame()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    return std::move(*imported.game);
}

// The game's string on a board, with room for more LEDs, and an LED on it that mixes the lamps
// 101, 276 and 339.
struct Insert {
    std::string string;
    std::string led;
};
Insert addInsert(model::Game& game)
{
    Insert insert;
    for (const Component* string : game.ofKind(ComponentKind::LedString)) {
        insert.string = string->id;
    }
    expect(!insert.string.empty(), "the minimal game has an LED string");
    set(game, insert.string, "amount", Value::integer(600));
    insert.led = add(game, ComponentKind::Led, insert.string);
    set(game, insert.led, "description", Value::string("Warp"));
    set(game, insert.led, "red", Value::integer(101));
    set(game, insert.led, "green", Value::integer(276));
    set(game, insert.led, "blue", Value::integer(339));
    return insert;
}

const Value* written(const Value& document, const std::string& description)
{
    const Value* strings = document.find("ledStripes");
    for (const Value& string : strings->items()) {
        const Value* lamps = string.find("lamps");
        if (!lamps || !lamps->isList()) {
            continue;
        }
        for (const Value& lamp : lamps->items()) {
            if (model::textField(lamp, "description") == description) {
                return &lamp;
            }
        }
    }
    return nullptr;
}

bool hasError(const model::Game& game, const std::string& id, const std::string& field)
{
    for (const validate::Issue& issue : validate::validate(game)) {
        if (issue.componentId == id && issue.field == field && issue.severity == Severity::Error) {
            return true;
        }
    }
    return false;
}

// libppuc's own word on the generated io-boards.yaml, when its validator is built.
void expectLibppuc(const model::Game& game, bool accepts, const std::string& what)
{
#ifdef PPUC_CONFIG_LIBPPUC_CHECK
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "io-boards.yaml";
    std::ofstream(file) << io::writeYaml(runtime::ioBoardsDocument(game));
    const std::filesystem::path log = folder.path() / "libppuc.log";
    const std::string command = std::string("\"") + PPUC_CONFIG_LIBPPUC_CHECK + "\" \"" +
                                file.string() + "\" > \"" + log.string() + "\" 2>&1";
    expect((std::system(command.c_str()) == 0) == accepts,
           std::string("libppuc ") + (accepts ? "accepts " : "refuses ") + what + ":\n" +
               io::readTextFile(log).value_or(std::string()));
#else
    (void)game;
    (void)accepts;
    std::cout << "skipped: libppuc's check of " << what << " (no libppuc-check)\n";
#endif
}

void testWritten()
{
    model::Game game = minimalGame();
    const Insert insert = addInsert(game);
    const std::string alone = add(game, ComponentKind::Led, insert.string);
    set(game, alone, "description", Value::string("Alone"));
    expect(model::intField(game.find(alone)->fields, "number") == 340,
           "a new LED is one past the highest lamp, the three mixed ones too");

    const Value document = runtime::ioBoardsDocument(game);
    const Value* warp = written(document, "Warp");
    expect(warp && model::intField(*warp, "red") == 101 &&
               model::intField(*warp, "green") == 276 && model::intField(*warp, "blue") == 339,
           "the three lamps are written");
    expect(!warp->find("number") && !warp->find("color"), "in place of the number and the color");
    expect(!hasError(game, insert.led, "red"), "and is fine");
    expectLibppuc(game, true, "an LED that mixes three lamps, and lamps above 255");

    // Read back, it is the same LED.
    runtime::FolderSource source;
    source.files = {runtime::kIoBoardsFile};
    source.read = [text = io::writeYaml(document)](const std::string& name) {
        return name == runtime::kIoBoardsFile ? std::optional<std::string>(text) : std::nullopt;
    };
    source.asset = [](const std::string& name) { return model::Asset{name, {}, {}, {}, {}}; };
    runtime::ImportResult imported = runtime::importGameFolder(source);
    expect(imported.game.has_value(), "the generated file imports");
    std::string where;
    expect(test::sameDocument(runtime::ioBoardsDocument(*imported.game), document, &where),
           "and is written the same: " + where);

    // Without the three it is an LED with one lamp again.
    for (const char* key : {"red", "green", "blue"}) {
        clear(game, insert.led, key);
    }
    const Value back = runtime::ioBoardsDocument(game);
    warp = written(back, "Warp");
    expect(warp && warp->find("number") && warp->find("color") && !warp->find("red"),
           "cleared, it has its number and color again");
    expectLibppuc(game, true, "the LED with one lamp");
}

// mixColors: written for an LED that mixes three lamps, and nowhere else.
void testMixedColors()
{
    model::Game game = minimalGame();
    const Insert insert = addInsert(game);
    const auto shown = [&] {
        return model::fieldShown(*model::fieldSpec(ComponentKind::Led, "mixColors"),
                                 game.find(insert.led)->fields);
    };
    expect(shown(), "an LED that mixes three lamps offers mixed colors");
    Value document = runtime::ioBoardsDocument(game);
    expect(!written(document, "Warp")->find("mixColors"), "not written unless chosen");
    set(game, insert.led, "mixColors", Value::boolean(true));
    document = runtime::ioBoardsDocument(game);
    expect(model::mixesColors(*written(document, "Warp")), "written when chosen");
    expectLibppuc(game, true, "an LED that mixes colors");

    // One lamp on the bus, not three: 256 inserts fit, one lamp more does not.
    std::set<int64_t> used;
    for (const Component& component : game.components()) {
        if (component.id != insert.led) {
            for (const int64_t lamp : model::lampsOf(component)) {
                used.insert(lamp);
            }
        }
    }
    int64_t next = 1000;
    for (std::size_t count = used.size() + 1; count < model::kMaxLamps; ++count) {
        const std::string led = add(game, ComponentKind::Led, insert.string);
        for (const char* key : {"red", "green", "blue"}) {
            set(game, led, key, Value::integer(next++));
        }
        set(game, led, "mixColors", Value::boolean(true));
    }
    expect(!hasError(game, game.game().id, ""), "256 inserts and lamps");
    expectLibppuc(game, true, "256 inserts and lamps");
    const std::string one = add(game, ComponentKind::Led, insert.string);
    set(game, one, "number", Value::integer(5000));
    expect(hasError(game, game.game().id, ""), "257 are too many");
    expectLibppuc(game, false, "257 inserts and lamps");

    // Left over from an LED that no longer mixes, it is not written.
    for (const char* key : {"red", "green", "blue"}) {
        clear(game, insert.led, key);
    }
    expect(!shown(), "one lamp has no color to mix");
    document = runtime::ioBoardsDocument(game);
    expect(!written(document, "Warp")->find("mixColors"), "and does not get the key");
}

// Every mistake the check calls an error is one libppuc refuses.
void testMistakes()
{
    {
        model::Game game = minimalGame();
        const Insert insert = addInsert(game);
        clear(game, insert.led, "blue");
        expect(hasError(game, insert.led, "blue"), "a lamp is missing");
        expectLibppuc(game, false, "an LED with two of the three lamps");
    }
    {
        model::Game game = minimalGame();
        const Insert insert = addInsert(game);
        clear(game, insert.led, "red");
        expect(hasError(game, insert.led, "red"), "the red one too");
        expectLibppuc(game, false, "an LED without its red lamp");
    }
    {
        model::Game game = minimalGame();
        const Insert insert = addInsert(game);
        set(game, insert.led, "green", Value::integer(0));
        expect(hasError(game, insert.led, "green"), "0 is no lamp");
        expectLibppuc(game, false, "lamp 0 in an LED that mixes three");
    }
    {
        model::Game game = minimalGame();
        const Insert insert = addInsert(game);
        set(game, insert.led, "ledRole", Value::string("flasher"));
        expect(hasError(game, insert.led, "red"), "a flasher does not mix lamps");
        expectLibppuc(game, false, "a flasher with three lamps");
    }
    {
        model::Game game = minimalGame();
        const Insert insert = addInsert(game);
        std::set<int64_t> used;
        for (const Component& component : game.components()) {
            for (const int64_t lamp : model::lampsOf(component)) {
                used.insert(lamp);
            }
        }
        for (int64_t number = 400; used.size() < model::kMaxLamps; ++number) {
            const std::string led = add(game, ComponentKind::Led, insert.string);
            set(game, led, "number", Value::integer(number));
            used.insert(number);
        }
        expect(!hasError(game, game.game().id, ""), "256 lamps");
        expectLibppuc(game, true, "256 lamps");
        const std::string one = add(game, ComponentKind::Led, insert.string);
        set(game, one, "number", Value::integer(5000));
        expect(hasError(game, game.game().id, ""), "257 are too many");
        expectLibppuc(game, false, "257 lamps");
    }
}

void testShown()
{
    model::Game game = minimalGame();
    const Insert insert = addInsert(game);
    const Component& led = *game.find(insert.led);
    expect(model::lampText(led.fields) == "101/276/339", "shown with its three lamps");
    expect(model::runtimeNumber(led) == 101, "it goes by its first");
    expect(runtime::wiringDocument(game).find("101/276/339") != std::string::npos,
           "wiring.md has them");
    const auto shown = [&](const char* key) {
        return model::fieldShown(*model::fieldSpec(ComponentKind::Led, key),
                                 game.find(insert.led)->fields);
    };
    expect(shown("red") && shown("green") && shown("blue") && !shown("number") && !shown("color"),
           "the form shows the three lamps, not the number and the color");
    clear(game, insert.led, "red");
    expect(shown("red") && shown("green") && shown("blue") && !shown("number"),
           "without red the others stay, to be cleared too");
    clear(game, insert.led, "green");
    clear(game, insert.led, "blue");
    expect(shown("red") && !shown("green") && !shown("blue") && shown("number") && shown("color"),
           "without all three it is the form of one lamp");
    set(game, insert.led, "green", Value::integer(276));
    set(game, insert.led, "blue", Value::integer(339));
    set(game, insert.led, "red", Value::integer(101));

    // A rule may name each of the three.
    const std::string rule = add(game, ComponentKind::Rule, game.game().id);
    game.find(rule)->attachments["lua"] =
        "ppuc.setLamp(276, 1)\nppuc.setLamp(339, 1)\nppuc.setLamp(277, 1)\n";
    int warned = 0;
    for (const validate::Issue& issue : validate::validate(game)) {
        warned += issue.componentId == rule && issue.message.find("no lamp") != std::string::npos;
    }
    expect(warned == 1, "the check knows the lamps an LED mixes, and 277 is none");
}

} // namespace

void runLampTests()
{
    testWritten();
    testMixedColors();
    testMistakes();
    testShown();
}
