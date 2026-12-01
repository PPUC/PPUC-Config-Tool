#include <algorithm>
#include "TestSupport.h"
#include "runtime/GameFolderImport.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"

using namespace ppucconfig;
using model::Component;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

project::SaveOptions options(const char* author)
{
    project::SaveOptions result;
    result.toolVersion = "test";
    result.author = author;
    result.nowMs = 1764547200000;
    return result;
}

model::Game openGame(const std::filesystem::path& path)
{
    project::OpenResult opened = project::openProject(path);
    expect(opened.game.has_value(), "opens " + path.string());
    return std::move(*opened.game);
}

void testSaveAndOpen()
{
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "minimal.ppuc";

    model::Game imported = openGame(test::fixture("minimal-game"));
    const project::SaveResult saved = project::saveProject(imported, file, options("alice"));
    expect(saved.ok, "saves: " + saved.error);
    expect(saved.stamped == static_cast<int>(imported.components().size()) + 1,
           "the first save gives every component a revision");

    model::Game opened = openGame(file);
    expect(opened.projectId() == imported.projectId(), "the project keeps its ID");
    expect(opened.components().size() == imported.components().size(),
           "every component comes back");
    for (std::size_t i = 0; i < opened.components().size(); ++i) {
        const Component& a = imported.components()[i];
        const Component& b = opened.components()[i];
        expect(a.id == b.id && a.kind == b.kind, "in their order, with their IDs");
        expect(a.fields == b.fields, "with their fields");
        expect(a.attachments == b.attachments, "with their attachments");
        expect(b.change.author == "alice" && b.change.revision == a.change.revision,
               "with their change information");
    }
    expect(opened.assets().size() == imported.assets().size(), "every asset comes back");

    // A save without a change gives nothing a new revision.
    const project::SaveResult again = project::saveProject(opened, file, options("bob"));
    expect(again.ok && again.stamped == 0, "an unchanged project keeps its revisions");

    // A change gives the changed component, and only it, a new revision by its author.
    Component& changed = opened.components().front();
    const std::string revision = changed.change.revision;
    changed.fields.set("description", Value::string("Cabinet IO"));
    const project::SaveResult third = project::saveProject(opened, file, options("bob"));
    expect(third.ok && third.stamped == 1, "one component changed");
    expect(changed.change.revision != revision && changed.change.author == "bob",
           "it has a new revision by its author");

    // The assets came through two saves that each read them from the file they replaced.
    io::ZipReader reader(file);
    expect(reader.read("pinmame/roms/minimal.zip") == std::string("rom bytes\n"),
           "the ROM is still in the project file");
    expect(reader.contains("io-boards.yaml") && reader.contains("rules/0010-attract.lua"),
           "the runtime part is in the project file");
}

void testRuntimePartIsAGameFolder()
{
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "minimal.ppuc";
    model::Game game = openGame(test::fixture("minimal-game"));
    expect(project::saveProject(game, file, options("alice")).ok, "saves");

    // Unzipped, the project file is a game folder: io-boards.yaml as the generator writes it.
    io::ZipReader reader(file);
    const std::optional<std::string> wiring = reader.read(runtime::kIoBoardsFile);
    expect(wiring.has_value(), "io-boards.yaml is at the top of the zip");
    const io::YamlParseResult parsed = io::parseYaml(*wiring);
    std::string where;
    expect(test::sameDocument(parsed.document, runtime::ioBoardsDocument(game), &where),
           "and is the generated one: " + where);
}

void testEditsOutsideTheToolAreNoticed()
{
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "minimal.ppuc";
    const std::filesystem::path edited = folder.path() / "edited.ppuc";
    model::Game game = openGame(test::fixture("minimal-game"));
    expect(project::saveProject(game, file, options("alice")).ok, "saves");

    {
        io::ZipReader reader(file);
        io::ZipWriter writer(edited);
        for (const std::string& name : reader.entryNames()) {
            if (name == runtime::kIoBoardsFile) {
                expect(writer.add(name, *reader.read(name) + "# edited by hand\n"),
                       "writes the edited file");
            } else {
                expect(writer.copyFrom(reader, name, name), "copies " + name);
            }
        }
        expect(writer.finish(), "finishes the edited copy");
    }
    const project::OpenResult opened = project::openProject(edited);
    expect(opened.game.has_value(), "the edited file opens");
    bool noticed = false;
    for (const std::string& message : opened.messages) {
        noticed = noticed || message.find("changed outside") != std::string::npos;
    }
    expect(noticed, "the edit of io-boards.yaml is reported");
}

void testDistributionHasNoProject()
{
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "minimal.ppuc";
    model::Game game = openGame(test::fixture("minimal-game"));
    expect(project::saveProject(game, file, options("alice")).ok, "saves");
    model::Game opened = openGame(file);

    const std::filesystem::path zip = folder.path() / "minimal.zip";
    const project::ExportResult zipped = project::exportForDistribution(opened, zip);
    expect(zipped.ok, "exports a zip: " + zipped.error);
    io::ZipReader reader(zip);
    for (const std::string& name : reader.entryNames()) {
        expect(name.rfind("project/", 0) != 0 && name.rfind("team/", 0) != 0,
               "the distribution has no project data: " + name);
    }
    expect(reader.contains("translite-on.png") && reader.contains("io-boards.yaml"),
           "but the game folder");

    // A folder that already holds a game, with a machine's state and a rule that is gone.
    const std::filesystem::path stick = folder.path() / "ppuc";
    std::filesystem::create_directories(stick / "rules");
    std::filesystem::create_directories(stick / "state");
    expect(io::writeTextFile(stick / "rules" / "0099-removed.lua", "-- gone\n"), "old rule");
    expect(io::writeTextFile(stick / "state" / "adjustments.yaml", "kept\n"), "state");
    const project::ExportResult exported = project::exportForDistribution(opened, stick);
    expect(exported.ok, "exports a folder: " + exported.error);
    expect(std::filesystem::exists(stick / "io-boards.yaml") &&
               std::filesystem::exists(stick / "rules" / "0010-attract.lua") &&
               std::filesystem::exists(stick / "pinmame" / "roms" / "minimal.zip"),
           "the folder has the game");
    expect(!std::filesystem::exists(stick / "rules" / "0099-removed.lua"),
           "a rule the project no longer has is gone");
    expect(io::readTextFile(stick / "state" / "adjustments.yaml") == std::string("kept\n"),
           "the machine's state is left alone");
    expect(!std::filesystem::exists(stick / "project"), "no project data in the folder");

    // The distribution opens again, as an import.
    const project::OpenResult reopened = project::openProject(zip);
    expect(reopened.game.has_value() && reopened.imported, "a distribution opens as an import");
}

void testNewerFormatIsRefused()
{
    test::TemporaryFolder folder;
    const std::filesystem::path file = folder.path() / "future.ppuc";
    {
        io::ZipWriter writer(file);
        expect(writer.add("project/manifest.json",
                          "{\"format\": \"PPUC config tool project\", \"formatVersion\": 99}"),
               "writes a manifest");
        expect(writer.finish(), "finishes");
    }
    const project::OpenResult opened = project::openProject(file);
    expect(!opened.game.has_value(), "a newer format is not opened");
    expect(!opened.messages.empty() &&
               opened.messages.front().find("newer") != std::string::npos,
           "and says why");
}

} // namespace

void testProjectMediaStayInTheProject()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    model::Asset manual;
    manual.path = std::string(model::kProjectMediaFolder) + "manuals/manual.pdf";
    manual.bytes = std::make_shared<const std::string>("%PDF");
    game.assets().push_back(manual);

    test::TemporaryFolder folder;
    const project::SaveResult saved = project::saveProject(game, folder.path() / "m.ppuc", {});
    expect(saved.ok && saved.issues.end() == std::find_if(saved.issues.begin(), saved.issues.end(),
                                                          [](const std::string& issue) {
                                                              return issue.find("manual") !=
                                                                     std::string::npos;
                                                          }),
           "a project medium is saved without an issue");
    const project::OpenResult opened = project::openProject(folder.path() / "m.ppuc");
    expect(opened.game.has_value(), "reopened");
    const auto found = std::find_if(opened.game->assets().begin(), opened.game->assets().end(),
                                    [&](const model::Asset& a) { return a.path == manual.path; });
    expect(found != opened.game->assets().end() && project::readAsset(*found) == std::string("%PDF"),
           "and read back");
    for (const std::string& message : opened.messages) {
        expect(message.find("does not know") == std::string::npos, "no unknown entry: " + message);
    }

    // Neither a folder nor a zip export has it.
    expect(project::exportForDistribution(*opened.game, folder.path() / "out").ok, "exported");
    expect(!std::filesystem::exists(folder.path() / "out" / "project"), "not in the folder");
    expect(project::exportForDistribution(*opened.game, folder.path() / "out.zip").ok, "zipped");
    io::ZipReader zip(folder.path() / "out.zip");
    expect(!zip.contains(manual.path), "not in the zip");
}

void runProjectFileTests()
{
    testSaveAndOpen();
    testRuntimePartIsAGameFolder();
    testEditsOutsideTheToolAreNoticed();
    testDistributionHasNoProject();
    testNewerFormatIsRefused();
    testProjectMediaStayInTheProject();
}
