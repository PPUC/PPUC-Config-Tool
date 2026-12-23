// LED strings on the PPUC/CPU, the bus master: the project keeps them on the machine itself, the
// game folder in cpuLedStripes, as libppuc's ValidateCpuLedStripes() takes them.

#include "TestSupport.h"

#include <cstdlib>
#include <fstream>
#include <iostream>

#include "edit/Clipboard.h"
#include "edit/History.h"
#include "io/Yaml.h"
#include "model/BoardHardware.h"
#include "model/Schema.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Wiring.h"
#include "runtime/WiringDiagram.h"
#include "validate/Validation.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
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

model::Game minimalGame(const char* master = "cpu")
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::setFieldAt(imported.game->game().fields, "rs485.master", Value::plain(master));
    return std::move(*imported.game);
}

Value segment(int number, int from, int to)
{
    Value range = Value::map();
    range.set("number", Value::integer(number));
    range.set("from", Value::integer(from));
    range.set("to", Value::integer(to));
    return range;
}

// A string of 60 LEDs on the PPUC/CPU, in two segments, with an effect on the second.
struct Speaker {
    std::string string;
    std::string effect;
};
Speaker addSpeaker(model::Game& game)
{
    Speaker speaker;
    speaker.string = add(game, ComponentKind::LedString, game.game().id);
    set(game, speaker.string, "description", Value::string("Speaker"));
    set(game, speaker.string, "amount", Value::integer(60));
    Value segments = Value::list();
    segments.push(segment(1, 0, 29));
    segments.push(segment(2, 30, 59));
    set(game, speaker.string, "segments", std::move(segments));
    speaker.effect = add(game, ComponentKind::LedEffect, speaker.string);
    set(game, speaker.effect, "segment", Value::integer(2));
    set(game, speaker.effect, "effect", Value::integer(44));
    return speaker;
}

std::size_t stringsIn(const model::Game& game, const char* section)
{
    const Value document = runtime::ioBoardsDocument(game);
    const Value* list = document.find(section);
    return list && list->isList() ? list->items().size() : 0;
}

bool hasIssue(const model::Game& game, const std::string& id, const std::string& field,
              validate::Severity severity)
{
    for (const validate::Issue& issue : validate::validate(game)) {
        if (issue.componentId == id && issue.field == field && issue.severity == severity) {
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
    const std::size_t onBoards = stringsIn(game, "ledStripes");
    expect(!runtime::ioBoardsDocument(game).find("cpuLedStripes"),
           "a game without such a string has no cpuLedStripes");
    const Speaker speaker = addSpeaker(game);
    expect(stringsIn(game, "ledStripes") == onBoards, "it is not among the boards' strings");
    const Value document = runtime::ioBoardsDocument(game);
    const Value* list = document.find("cpuLedStripes");
    expect(list && list->items().size() == 1, "it is in cpuLedStripes");
    const Value& string = list->items()[0];
    expect(!string.find("board") && model::intField(string, "port") == 21,
           "without a board, on the first port");
    expect(string.find("segments")->items().size() == 2 &&
               string.find("effects")->items().size() == 1 &&
               model::intField(string.find("effects")->items()[0], "segment") == 2,
           "with its segments and its effect");
    expect(!hasIssue(game, speaker.string, "board", validate::Severity::Error) &&
               !hasIssue(game, speaker.string, "port", validate::Severity::Error),
           "and is fine");
    expectLibppuc(game, true, "a string on the PPUC/CPU");

    // Read back, it is the same machine, and one with a PPUC/CPU.
    runtime::FolderSource source;
    source.files = {runtime::kIoBoardsFile};
    source.read = [text = io::writeYaml(document)](const std::string& name) {
        return name == runtime::kIoBoardsFile ? std::optional<std::string>(text) : std::nullopt;
    };
    source.asset = [](const std::string& name) { return model::Asset{name, {}, {}, {}, {}}; };
    runtime::ImportResult imported = runtime::importGameFolder(source);
    expect(imported.game.has_value(), "the generated file imports");
    const auto strings =
        imported.game->childrenOf(imported.game->game().id, ComponentKind::LedString);
    expect(strings.size() == 1 && model::isOnCpu(*imported.game, *strings.front()),
           "the string is on the PPUC/CPU again");
    expect(model::busMaster(*imported.game) == model::BusMaster::Cpu,
           "which the file says is the bus master");
    std::string where;
    expect(test::sameDocument(runtime::ioBoardsDocument(*imported.game), document, &where),
           "and written the same: " + where);

    // Disabled, it is left out.
    set(game, speaker.string, "enabled", Value::boolean(false));
    expect(stringsIn(game, "cpuLedStripes") == 0, "a disabled one is left out");
}

void testPorts()
{
    model::Game game = minimalGame();
    std::vector<std::string> ids;
    for (int port = 21; port <= 24; ++port) {
        ids.push_back(add(game, ComponentKind::LedString, game.game().id));
        expect(model::intField(game.find(ids.back())->fields, "port") == port,
               "each new string on the next free port");
    }
    expect(model::portLabel(model::kCpuTypeName, 23) == "3", "shown as 1 to 4");
    const std::string fifth = add(game, ComponentKind::LedString, game.game().id);
    expect(!game.find(fifth)->fields.find("port"), "there are only four");
    set(game, fifth, "port", Value::integer(22));
    expect(hasIssue(game, fifth, "port", validate::Severity::Error), "two strings on one port");
    set(game, fifth, "port", Value::integer(29));
    expect(hasIssue(game, fifth, "port", validate::Severity::Error), "a board's LED port");
    for (const model::BoardType& type : model::boardTypes()) {
        expect(type.name != model::kCpuTypeName, "the PPUC/CPU is no type of I/O board");
    }

    // Onto a board and back, the port follows; one edit each.
    std::string board;
    for (const Component* candidate : game.ofKind(ComponentKind::Board)) {
        if (game.childrenOf(candidate->id, ComponentKind::LedString).empty()) {
            board = candidate->id;
        }
    }
    expect(!board.empty(), "a board with its LED port free");
    set(game, ids[2], "board", Value::string(board));
    expect(model::intField(game.find(ids[2])->fields, "port") == 29, "on a board, its LED port");
    expect(!hasIssue(game, ids[2], "port", validate::Severity::Error), "which it can use");
    set(game, ids[2], "board", Value::string(game.game().id));
    expect(model::intField(game.find(ids[2])->fields, "port") == 23, "back on the port left free");
}

// Every mistake the check calls an error is one libppuc refuses.
void testMistakes()
{
    using validate::Severity;
    {
        model::Game game = minimalGame("usb");
        const Speaker speaker = addSpeaker(game);
        expect(hasIssue(game, speaker.string, "board", Severity::Error),
               "left on the PPUC/CPU with a USB adapter as the master");
        model::setFieldAt(game.game().fields, "rs485.master", std::nullopt);
        expect(hasIssue(game, speaker.string, "board", Severity::Warning),
               "a machine that does not say it has a PPUC/CPU");
    }
    {
        model::Game game = minimalGame();
        const Speaker speaker = addSpeaker(game);
        set(game, speaker.string, "segments", Value::list());
        set(game, speaker.effect, "segment", Value::integer(0));
        set(game, speaker.string, "amount", Value::integer(0));
        expect(hasIssue(game, speaker.string, "amount", Severity::Error), "no LEDs");
        expectLibppuc(game, false, "a string without LEDs");
    }
    {
        model::Game game = minimalGame();
        const Speaker speaker = addSpeaker(game);
        Value segments = Value::list();
        for (int i = 0; i < 10; ++i) {
            segments.push(segment(i, i, i));
        }
        set(game, speaker.string, "segments", segments);
        expect(!hasIssue(game, speaker.string, "segments", Severity::Error), "ten segments");
        expectLibppuc(game, true, "ten segments");
        segments.push(segment(10, 10, 10));
        set(game, speaker.string, "segments", segments);
        expect(hasIssue(game, speaker.string, "segments", Severity::Error), "eleven are too many");
        expectLibppuc(game, false, "eleven segments");
    }
    {
        model::Game game = minimalGame();
        const Speaker speaker = addSpeaker(game);
        set(game, speaker.effect, "segment", Value::integer(7));
        expect(hasIssue(game, speaker.effect, "segment", Severity::Error),
               "an effect on a segment the string does not have");
        expectLibppuc(game, false, "an effect without its segment");
    }
    {
        model::Game game = minimalGame();
        const Speaker speaker = addSpeaker(game);
        const std::string led = add(game, ComponentKind::Led, speaker.string);
        expect(hasIssue(game, led, "ledRole", Severity::Error), "a lamp on the PPUC/CPU");
        const Value document = runtime::ioBoardsDocument(game);
        const Value* lamps = document.find("cpuLedStripes")->items()[0].find("lamps");
        expect(!lamps || lamps->isEmpty(), "is not written, so that ppuc still starts");
        expectLibppuc(game, true, "the string without the lamp");
    }
}

void testCopies()
{
    model::Game game = minimalGame();
    const Speaker speaker = addSpeaker(game);
    std::vector<std::string> made;
    apply(game, edit::duplicateComponents(game, {speaker.string}, &made));
    expect(made.size() == 1 && model::isOnCpu(game, *game.find(made.front())),
           "a duplicate is on the PPUC/CPU too");
    expect(model::intField(game.find(made.front())->fields, "port") == 22 &&
               game.childrenOf(made.front(), ComponentKind::LedEffect).size() == 1,
           "on a port of its own, with its effect");
    // Copied to another machine, onto its string on the PPUC/CPU.
    model::Game other = minimalGame();
    const Speaker target = addSpeaker(other);
    const edit::PasteResult pasted = edit::pasteComponents(
        other, edit::copyComponents(game, {speaker.string}), target.string);
    expect(pasted.error.empty() && pasted.newIds.size() == 1, "pasted: " + pasted.error);
    apply(other, pasted.command);
    expect(model::isOnCpu(other, *other.find(pasted.newIds.front())), "onto the PPUC/CPU there");
}

void testWiring()
{
    model::Game game = minimalGame();
    expect(runtime::wiringDocument(game).find("## PPUC/CPU") == std::string::npos,
           "no PPUC/CPU section without strings on it");
    const std::size_t sheets = runtime::wiringDiagram(game).size();
    const Speaker speaker = addSpeaker(game);
    const std::string document = runtime::wiringDocument(game);
    const std::size_t section = document.find("## PPUC/CPU");
    expect(section != std::string::npos, "wiring.md has the PPUC/CPU");
    const std::string text = document.substr(section);
    expect(text.find("### LED string: Speaker\n\n- Port: 1\n") != std::string::npos,
           "with the string and its port:\n" + text.substr(0, 400));
    expect(text.find("| 31 |  | segment 2 |") != std::string::npos, "and its segments");
    const std::vector<runtime::DiagramSheet> drawn = runtime::wiringDiagram(game);
    expect(drawn.size() == sheets + 1 && drawn.back().title == "PPUC/CPU",
           "the wiring diagram has a sheet of its own for it");
    bool named = false;
    for (const auto& item : drawn.back().items) {
        named = named || item.componentId == speaker.string;
    }
    expect(named, "with the string, to click");
}

} // namespace

void runCpuLedTests()
{
    testWritten();
    testPorts();
    testMistakes();
    testCopies();
    testWiring();
}
