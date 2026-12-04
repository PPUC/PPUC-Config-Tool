// The real games of the PPUC workspace, where they are checked out beside this repository
// (PPUC_CONFIG_STACK_DIR): their io-boards.yaml imported and generated again has to say what it
// said. Skipped, with a note, for a game that is not there, as ppuc's Time Warp test is.

#include "TestSupport.h"
#include <regex>
#include <sstream>
#include <set>

#include "io/Yaml.h"
#include "model/IniKeys.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"

using namespace ppucconfig;
using test::expect;
using value::Value;

namespace {

void roundTrip(const std::string& name, const std::filesystem::path& folder)
{
    const std::filesystem::path wiring = folder / runtime::kIoBoardsFile;
    if (!std::filesystem::exists(wiring)) {
        std::cout << "skipped: " << name << " (no " << wiring.string() << ")\n";
        return;
    }
    // Only the files the round trip is about: a game folder of the workspace can hold
    // config-tool's content export and other large things beside them.
    runtime::FolderSource source;
    source.files = {runtime::kIoBoardsFile, runtime::kGameFile};
    source.read = [folder](const std::string& file) { return io::readTextFile(folder / file); };
    source.asset = [](const std::string& file) { return model::Asset{file, {}, {}, {}, {}}; };

    const runtime::ImportResult imported = runtime::importGameFolder(source);
    expect(imported.game.has_value(), name + " imports");
    for (const std::string& message : imported.messages) {
        std::cout << name << ": " << message << '\n';
    }
    std::vector<std::string> issues;
    const Value generated = runtime::ioBoardsDocument(*imported.game, &issues);
    expect(issues.empty(), name + " generates without issues");

    io::YamlParseResult original = io::readYamlFile(wiring);
    expect(original.error.empty(), name + " parses");
    for (const char* block : {"tilt", "ballSave", "emGame", "kit"}) {
        original.document.remove(block);
    }
    // An older layout's [Paths] Serial is the machine's serial port now
    // (runtime::dropObsoleteIniKeys), in place of the file's placeholder.
    if (const Value* port = original.document.find("serialPort");
        port && port->text() == "dummy" && generated.find("serialPort")) {
        original.document.set("serialPort", *generated.find("serialPort"));
    }
    std::string where;
    expect(test::sameDocument(generated, original.document, &where),
           name + ": io-boards.yaml comes back as it was: " + where);

    if (const std::optional<std::string> text = io::readTextFile(folder / runtime::kGameFile)) {
        const io::YamlParseResult gameYaml = io::parseYaml(*text);
        const Value* imported_game = test::settingAt(*imported.game, runtime::kGameGameYaml);
        for (const Value::Member& member : gameYaml.document.members()) {
            expect(imported_game && imported_game->find(member.first),
                   name + ": game.yaml's " + member.first + " is kept");
        }
    }
    std::cout << "checked: " << name << '\n';
}

// The INI keys the editor offers are those of ppuc's reference, no more and no fewer. When this
// fails, run tools/generate-ini-keys.py (its header says how).
void iniKeysMatchReference(const std::filesystem::path& reference)
{
    const std::optional<std::string> text = io::readTextFile(reference);
    if (!text) {
        std::cout << "skipped: the INI keys (no " << reference.string() << ")\n";
        return;
    }
    std::set<std::string> referenceKeys;
    std::string section;
    static const std::regex header(R"(^\[([^\]]+)\]\s*$)");
    static const std::regex key(R"(^([A-Za-z][A-Za-z0-9]*)\s*=.*$)");
    // A key shown commented out stands on its own, a blank line after it.
    static const std::regex commentedKey(R"(^#\s*([A-Za-z][A-Za-z0-9]*)\s*=.*$)");
    std::vector<std::string> lines;
    std::istringstream stream(*text);
    for (std::string line; std::getline(stream, line);) {
        lines.push_back(line);
    }
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::smatch match;
        const bool alone = i + 1 >= lines.size() ||
                           lines[i + 1].find_first_not_of(" \t\r") == std::string::npos;
        if (std::regex_match(lines[i], match, header)) {
            section = match[1];
        } else if (!section.empty() && (std::regex_match(lines[i], match, key) ||
                                        (alone && std::regex_match(lines[i], match, commentedKey)))) {
            referenceKeys.insert(section + "." + match[1].str());
        }
    }
    std::set<std::string> tableKeys;
    for (const model::IniKey& entry : model::iniKeys()) {
        const std::string name = std::string(entry.section) + "." + std::string(entry.key);
        if (entry.documented) {
            tableKeys.insert(name);
        } else {
            expect(referenceKeys.count(name) == 0,
                   name + " is in ppuc's INI reference now; remove it from SUPPLEMENT in "
                          "tools/generate-ini-keys.py and run it");
        }
    }
    for (const std::string& entry : referenceKeys) {
        expect(tableKeys.count(entry) == 1,
               entry + " is in ppuc's INI reference but not in the tool's table; run "
                       "tools/generate-ini-keys.py");
    }
    for (const std::string& entry : tableKeys) {
        expect(referenceKeys.count(entry) == 1,
               entry + " is in the tool's table but no longer in ppuc's INI reference; run "
                       "tools/generate-ini-keys.py");
    }
    std::cout << "checked: the INI keys against ppuc's reference\n";
}

} // namespace

void runStackGameTests()
{
    const std::filesystem::path stack = PPUC_CONFIG_STACK_DIR;
    iniKeysMatchReference(stack / "ppuc" / "examples" / "ppuc-pinmame.ini");
    roundTrip("emdemo", stack / "ppuc_games" / "emdemo");
    roundTrip("tmwrp", stack / "ppuc_games" / "tmwrp");
    roundTrip("Trinity", stack / "trinity" / "config");
}
