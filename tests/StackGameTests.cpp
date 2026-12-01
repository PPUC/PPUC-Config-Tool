// The real games of the PPUC workspace, where they are checked out beside this repository
// (PPUC_CONFIG_STACK_DIR): their io-boards.yaml imported and generated again has to say what it
// said. Skipped, with a note, for a game that is not there, as ppuc's Time Warp test is.

#include "TestSupport.h"
#include "io/Yaml.h"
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
    std::string where;
    expect(test::sameDocument(generated, original.document, &where),
           name + ": io-boards.yaml comes back as it was: " + where);

    if (const std::optional<std::string> text = io::readTextFile(folder / runtime::kGameFile)) {
        const io::YamlParseResult gameYaml = io::parseYaml(*text);
        const Value* imported_game =
            imported.game->game().fields.find(runtime::kGameGameYaml);
        for (const Value::Member& member : gameYaml.document.members()) {
            expect(imported_game && imported_game->find(member.first),
                   name + ": game.yaml's " + member.first + " is kept");
        }
    }
    std::cout << "checked: " << name << '\n';
}

} // namespace

void runStackGameTests()
{
    const std::filesystem::path stack = PPUC_CONFIG_STACK_DIR;
    roundTrip("emdemo", stack / "ppuc_games" / "emdemo");
    roundTrip("tmwrp", stack / "ppuc_games" / "tmwrp");
    roundTrip("Trinity", stack / "trinity" / "config");
}
