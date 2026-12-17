// config-tool's default_content_deploy export: the hand-made fixture (fixtures/content-game) for
// what the importer does with each kind of node, and Flash's archive export from ppuc_games for
// what config-tool's exporter wrote from the same content.

#include <cstdlib>
#include <fstream>
#include <set>

#include <algorithm>

#include "TestSupport.h"
#include "import/ContentImport.h"
#include "model/IniPages.h"
#include "model/Schema.h"
#include "io/Ini.h"
#include "io/Yaml.h"
#include "project/ProjectFile.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

const runtime::GeneratedFile* generatedFile(const runtime::RuntimePart& part,
                                            const std::string& path)
{
    for (const runtime::GeneratedFile& file : part.files) {
        if (file.path == path) {
            return &file;
        }
    }
    return nullptr;
}

const Value& entryNumbered(const Value& list, int64_t number)
{
    for (const Value& entry : list.items()) {
        if (model::intField(entry, "number") == number) {
            return entry;
        }
    }
    test::fail("no entry " + std::to_string(number));
}

// libppuc's own validator on a generated io-boards.yaml, when it is built.
void expectLibppucAccepts(const std::string& yaml, const std::string& what)
{
#ifdef PPUC_CONFIG_LIBPPUC_CHECK
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "io-boards.yaml";
    std::ofstream(file) << yaml;
    const std::filesystem::path log = folder.path() / "libppuc.log";
    const std::string command = std::string("\"") + PPUC_CONFIG_LIBPPUC_CHECK + "\" \"" +
                                file.string() + "\" > \"" + log.string() + "\" 2>&1";
    const int status = std::system(command.c_str());
    expect(status == 0, "libppuc accepts " + what + ":\n" +
                            io::readTextFile(log).value_or(std::string()));
#else
    (void)yaml;
    std::cout << "skipped: libppuc's check of " << what << " (no libppuc-check)\n";
#endif
}

void testFixture()
{
    const std::filesystem::path folder = test::fixture("content-game");
    expect(dcd::isContentFolder(folder), "the fixture is a content folder");
    expect(dcd::listContentGames(folder).size() == 2, "it holds two games");

    const dcd::ContentImportResult ambiguous = dcd::importContent(folder);
    expect(!ambiguous.game && !ambiguous.messages.empty() &&
               ambiguous.messages.front().find("Test Game") != std::string::npos,
           "without a choice the import lists the games");

    dcd::ContentImportResult imported = dcd::importContent(folder, "Test Game");
    expect(imported.game.has_value(), "the test game imports");
    const model::Game& game = *imported.game;
    expect(game.game().id == "00000000-0000-4000-8000-000000000001",
           "the game keeps its Drupal UUID");
    expect(game.find("00000000-0000-4000-8000-000000000003") != nullptr,
           "a switch keeps its Drupal UUID");
    expect(game.ofKind(ComponentKind::Board).size() == 2,
           "only this game's boards, not the one leaked from another game");
    bool reported = false;
    for (const std::string& message : imported.messages) {
        reported = reported || message.find("switch.field_trigger") != std::string::npos;
    }
    expect(reported, "a field of an older schema is reported");

    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    // The one issue: a switch group names the disabled switch 24, which is left out of it.
    expect(part.issues.size() == 1 &&
               part.issues[0] ==
                   "switchGroups.lanes.switches names switch 24 (Removed), which is disabled; left out",
           "the imported game generates with the one expected issue");
    const io::YamlParseResult wiring =
        io::parseYaml(generatedFile(part, runtime::kIoBoardsFile)->bytes);
    const Value& document = wiring.document;

    expect(model::textField(document, "platform") == "WPC", "the platform is the term's name");
    expect(model::textField(document, "serialPort") == "/dev/ttyAMA0",
           "the serial port comes from the settings");
    const Value& boards = *document.find("boards");
    expect(model::textField(boards.items()[0], "type") == "IO_16_8_1", "the board's type");
    expect(boards.items()[0].find("firstInChain") != nullptr, "first in chain on a polled board");
    expect(boards.items()[1].find("pollEvents")->text() == "true",
           "a board with a matrix switch is polled");

    const Value& switches = *document.find("switches");
    expect(switches.items().size() == 3, "the unpublished switch is left out");
    expect(model::intField(switches.items()[0], "number") == 23 &&
               model::intField(switches.items()[2], "number") == 112,
           "switches by number");
    expect(model::intField(entryNumbered(switches, 23), "port") == 3,
           "pin 1 of an IO_16_8_1 is GPIO 3");
    expect(model::intField(entryNumbered(switches, 23), "debounce") == 20, "the debounce");
    expect(model::textField(entryNumbered(switches, 112), "debounceMode") == "fastFlip",
           "the debounce mode term");
    expect(entryNumbered(switches, 23).find("cableColors") == nullptr,
           "cable colors stay in the project");

    const Value& outputs = *document.find("pwmOutput");
    const Value& flipper = entryNumbered(outputs, 45);
    expect(model::intField(flipper, "port") == 20, "pin 18 of an IO_16_8_1 is GPIO 20");
    expect(model::intField(flipper, "fastFlipSwitch") == 112, "the fast-flip switch's number");
    expect(flipper.find("stopSwitches")->items()[0].text() == "111", "the stop switch's number");
    expect(model::intField(entryNumbered(outputs, 1), "fastFlipSwitch") == 0,
           "no fast-flip switch is 0");

    const Value& led = document.find("ledStripes")->items()[0].find("lamps")->items()[0];
    expect(model::textField(led, "color") == "10FF8000",
           "an RGBW string's LED color carries its white first");
    expect(document.find("ledStripes")->items()[0].find("segments")->items().size() == 1,
           "the string's segment");

    const Value& matrix = *document.find("switchMatrix");
    expect(model::intField(matrix.find("switches")->items()[0], "board") == 3 &&
               model::intField(matrix.find("switches")->items()[0], "port") == 5,
           "the matrix switch on its matrix's board, at its position");

    const Value* lanes = document.find("switchGroups") ? document.find("switchGroups")->find("lanes")
                                                       : nullptr;
    // Switch 24 is disabled, so not in the generated group (the one issue above).
    expect(lanes && lanes->find("switches")->items().size() == 1 &&
               model::intField(lanes->find("switches")->items()[0], "") == 0 &&
               lanes->find("switches")->items()[0].text() == "23",
           "the switch group from the free text, without 'buttons'");
    const Value* stored = test::settingAt(game, "ioBoards.switchGroups.lanes.switches");
    expect(stored && stored->items().size() == 2 && stored->items()[0].isString(),
           "kept in the project as references to the switches");
    expect(document.find("switchGroups")->find("buttons") == nullptr,
           "'buttons' is ppuc's own group");
    expect(document.find("coilGiMappings")->items().size() == 2, "one mapping per GI string");

    const io::YamlParseResult gameYaml =
        io::parseYaml(generatedFile(part, runtime::kGameFile)->bytes);
    const Value& tilt = *gameYaml.document.find("tilt");
    expect(tilt.find("switches")->items()[0].text() == "14" &&
               model::intField(tilt, "warnings") == 1,
           "tilt from the matrix switch with the role, and the game's warnings");
    const Value& save = *gameYaml.document.find("ballSave");
    expect(save.find("drainSwitches")->items()[0].text() == "23" &&
               model::intField(save, "kickCoil") == 1 && model::intField(save, "seconds") == 10,
           "ball save from the roles 'trough' and 'troughKick'");
    // Stored as references, so they follow a renumbered device.
    expect(test::settingAt(game, runtime::kGameGameYaml)->find("ballSave")->find("kickCoil")
                   ->text() == "00000000-0000-4000-8000-000000000008",
           "the kick coil is stored as the output's ID");

    const Value ini = io::parseIni(generatedFile(part, runtime::kIniFile)->bytes);
    expect(model::textField(*ini.find("Game"), "Rom") == "test_l1", "the ROM from the settings");
    expect(model::textField(*ini.find("Runtime"), "BallSearch") == "true", "a settings flag");
    expect(model::textField(*ini.find("ZeDMD"), "Enabled") == "0", "a 0/1 settings flag");
    expect(model::textField(*ini.find("Runtime"), "NvramSave") == "true",
           "a key the settings do not set has config-tool's default");

    expect(generatedFile(part, "rules/0010-ball-save.lua") != nullptr,
           "the rule, named as config-tool names it");
    bool rom = false;
    const model::Game resolved = runtime::resolveDefault(game);
    for (const model::Asset& asset : resolved.assets()) {
        rom = rom || (asset.path == "pinmame/roms/test_l1.zip" && asset.bytes &&
                      *asset.bytes == "rom bytes\n");
    }
    expect(rom, "the ROM's inlined bytes are an asset at the place config-tool copied it to");

    expectLibppucAccepts(generatedFile(part, runtime::kIoBoardsFile)->bytes,
                         "the imported test game");
}

// Flash's archive export holds the content and, beside it, what config-tool's exporter wrote
// from it at the same moment: game.yml (io-boards.yaml and game.yaml in one), ppuc.ini, rules.
void testFlashArchive()
{
#ifdef PPUC_CONFIG_FLASH_ARCHIVE_DIR
    const std::filesystem::path archive = PPUC_CONFIG_FLASH_ARCHIVE_DIR;
    dcd::ContentImportResult imported = dcd::importContent(archive / "content", "Flash");
    expect(imported.game.has_value(), "Flash imports from its archive");
    // Its music with titles and credits, as config-tool wrote music/tracks.yaml.
    // The music is the game's: on its variant.
    const model::Component* flashVariant = runtime::defaultVariant(*imported.game);
    const value::Value* music =
        flashVariant ? flashVariant->fields.find(runtime::kGameMusic) : nullptr;
    expect(music && music->items().size() == 14, "Flash's 14 music titles");
    expect(!imported.game->game().fields.find(runtime::kGameMusic),
           "the machine keeps no music list");
    if (!music) {
        return;
    }
    for (const value::Value& track : music->items()) {
        const std::string file = model::textField(track, "file");
        expect(std::any_of(imported.game->assets().begin(), imported.game->assets().end(),
                           [&](const model::Asset& a) { return a.path == "music/" + file; }),
               "the title of music/" + file + " names a file of the game");
    }
    expect(model::textField(music->items()[0], "title") == "Dramatic Sky", "with its title");

    // Its manual and location pictures, in the project only.
    for (const std::string& path :
         {std::string(model::kProjectMediaFolder) + "locations/switches.png",
          std::string(model::kProjectMediaFolder) + "locations/lamps.png"}) {
        expect(std::any_of(imported.game->assets().begin(), imported.game->assets().end(),
                           [&](const model::Asset& a) { return a.path == path; }),
               "Flash has " + path);
    }
    expect(std::any_of(imported.game->assets().begin(), imported.game->assets().end(),
                       [](const model::Asset& a) {
                           return a.path.rfind(std::string(model::kProjectMediaFolder) + "manuals/",
                                               0) == 0;
                       }),
           "and its manual");

    // Its slides: every one, its pictures once however many slides share them.
    const std::vector<const model::Component*> slides =
        imported.game->ofKind(model::ComponentKind::Slide);
    expect(slides.size() == 26, "Flash's 26 slides, not " + std::to_string(slides.size()));
    std::size_t pictures = 0;
    for (const model::Asset& asset : imported.game->assets()) {
        pictures += asset.path.rfind("slides/", 0) == 0 ? 1 : 0;
    }
    expect(pictures == 6, "six slide pictures, not " + std::to_string(pictures));
    const auto topLanes = std::find_if(slides.begin(), slides.end(), [](const model::Component* c) {
        return model::textField(c->fields, "title") == "Top lanes";
    });
    expect(topLanes != slides.end(), "the top lanes slide");
    const value::Value* markers = (*topLanes)->fields.find("markers");
    expect(markers && markers->items().size() == 4 &&
               model::textField(markers->items()[0], "fromX") == "0.383" &&
               model::textField((*topLanes)->fields, "image") == "playfield.jpg",
           "its four markers with where their arrows start, on the playfield picture");
    for (const model::Component* slide : slides) {
        expect(model::textField(slide->fields, "text").find('<') == std::string::npos,
               "slide text without markup");
    }
    const value::Value document = runtime::slidesDocument(*imported.game);
    const std::vector<value::Value> credits = runtime::musicCreditSlides(*imported.game);
    std::size_t shown = 0;
    for (const model::Component* slide : slides) {
        shown += model::isEnabled(slide->fields) ? 1 : 0;
    }
    expect(!credits.empty() && document.find("slides")->items().size() == shown + credits.size(),
           "slides.yaml: the " + std::to_string(shown) + " published slides, then " +
               std::to_string(credits.size()) + " of music credits, not " +
               std::to_string(document.find("slides")->items().size()));
    expect(model::textField(document.find("slides")->items().back(), "title").rfind("Music", 0) == 0,
           "the credits come last");

    // The game folder written and read again: the same slides, the credits not doubled.
    {
        test::TemporaryFolder folder;
        const project::ExportResult exported =
            project::exportForDistribution(*imported.game, folder.path() / "flash");
        expect(exported.ok, "Flash exports: " + exported.error);
        runtime::ImportResult again = runtime::importGameFolder(folder.path() / "flash");
        expect(again.game.has_value(), "the exported folder imports");
        // A game folder has the published slides only: drafts stay in the project.
        expect(again.game->ofKind(model::ComponentKind::Slide).size() == shown,
               "with its published slides, not " +
                   std::to_string(again.game->ofKind(model::ComponentKind::Slide).size()));
        std::string where;
        expect(test::sameDocument(runtime::slidesDocument(*again.game), document, &where),
               "and the same slides.yaml: " + where);
    }
    const runtime::RuntimePart part = runtime::generateRuntimePart(*imported.game);
    expect(part.issues.empty(), "Flash generates without issues");

    Value generated = io::parseYaml(generatedFile(part, runtime::kIoBoardsFile)->bytes).document;
    if (const runtime::GeneratedFile* gameFile = generatedFile(part, runtime::kGameFile)) {
        for (const Value::Member& member : io::parseYaml(gameFile->bytes).document.members()) {
            generated.set(member.first, member.second);
        }
    }
    // The archive is older than config-tool's board types, which the exporter writes since.
    for (Value& board : generated.find("boards")->items()) {
        board.remove("type");
    }
    const io::YamlParseResult exported =
        io::readYamlFile(archive / "content" / "ppuc" / "game.yml");
    std::string where;
    expect(test::sameDocument(exported.document, generated, &where),
           "Flash's wiring is what config-tool exported: " + where);

    // ppuc.ini: every key the archive has, with its value; keys beyond it are those config-tool
    // added to its exporter after the archive was made.
    const Value exportedIni =
        io::parseIni(io::readTextFile(archive / "content" / "ppuc" / "ppuc.ini").value_or(""));
    const Value generatedIni = io::parseIni(generatedFile(part, runtime::kIniFile)->bytes);
    for (const Value::Member& section : exportedIni.members()) {
        for (const Value::Member& key : section.second.members()) {
            // A path setting of an older layout is not carried over: the package's folders
            // say where the files are (runtime::dropObsoleteIniKeys).
            if (model::isObsoleteIniKey(section.first, key.first)) {
                expect(!generatedIni.find(section.first) ||
                           !generatedIni.find(section.first)->find(key.first),
                       "ppuc.ini [" + section.first + "] " + key.first + " is not written");
                continue;
            }
            const Value* ours = generatedIni.find(section.first)
                                    ? generatedIni.find(section.first)->find(key.first)
                                    : nullptr;
            expect(ours && ours->text() == key.second.text(),
                   "ppuc.ini [" + section.first + "] " + key.first + " as exported");
        }
    }
    const std::set<std::string> later = {"Runtime.NoTimeFence", "Runtime.SwitchIdleRefreshPolls",
                                         "Runtime.SwitchMinHoldMs", "Runtime.NvramSave",
                                         "PinDMD3.Enabled"};
    for (const Value::Member& section : generatedIni.members()) {
        for (const Value::Member& key : section.second.members()) {
            const Value* theirs = exportedIni.find(section.first)
                                      ? exportedIni.find(section.first)->find(key.first)
                                      : nullptr;
            expect(theirs || later.count(section.first + "." + key.first),
                   "ppuc.ini [" + section.first + "] " + key.first +
                       " is neither exported nor a key config-tool added later");
        }
    }

    for (const auto& entry :
         std::filesystem::directory_iterator(archive / "content" / "ppuc" / "rules")) {
        const std::string name = "rules/" + entry.path().filename().string();
        const runtime::GeneratedFile* rule = generatedFile(part, name);
        expect(rule && rule->bytes == io::readTextFile(entry.path()).value_or(""),
               name + " is the exported rule, byte for byte");
    }
    expectLibppucAccepts(generatedFile(part, runtime::kIoBoardsFile)->bytes, "Flash");
    std::cout << "checked: Flash against its archive export\n";
#else
    std::cout << "skipped: Flash's archive export (ppuc_games is not beside this repository)\n";
#endif
}

} // namespace

// config-tool's formatted fields are HTML; the description takes their text.
void testPlainTextOfHtml()
{
    expect(dcd::plainTextOfHtml("<p>Williams Flash</p>") == "Williams Flash", "a paragraph");
    expect(dcd::plainTextOfHtml("<p>One</p>\r\n<p>Two &amp; three<br>four</p>") ==
               "One\nTwo & three\nfour",
           "paragraphs and line breaks are lines, entities decoded");
    expect(dcd::plainTextOfHtml("<ul><li>a</li><li><strong>b</strong></li></ul>") == "- a\n- b",
           "list items are dashed lines, inline tags go");
    expect(dcd::plainTextOfHtml("Plain &lt;text&gt; &#252;ber&nbsp;&#x41;") == "Plain <text> \u00fcber A",
           "plain text keeps, numeric entities decode");
    expect(dcd::plainTextOfHtml("<p>&nbsp;</p>").empty(), "an empty paragraph is nothing");
}

void runContentImportTests()
{
    testPlainTextOfHtml();
    testFixture();
    testFlashArchive();
}
