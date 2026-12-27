#include <algorithm>
#include "TestSupport.h"
#include "runtime/GameFolderImport.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "project/AgentFiles.h"
#include "project/GitRemote.h"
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

// A project folder: the project file's entries as files, for a git repository.
void testProjectFolder()
{
    test::TemporaryFolder folder;
    const std::filesystem::path project = folder.path() / "repo" / "game";
    model::Game imported = openGame(test::fixture("minimal-game"));
    project::SaveResult saved = project::saveProject(imported, project, options("alice"));
    expect(saved.ok, "saves into a new folder: " + saved.error);
    expect(std::filesystem::exists(project / "project" / "manifest.json") &&
               std::filesystem::exists(project / "io-boards.yaml") &&
               !std::filesystem::exists(project / "pinmame" / "roms" / "minimal.zip") &&
               std::filesystem::exists(project / "tables" / "minimal" / "pinmame" / "roms" /
                                       "minimal.zip"),
           "the folder holds what the project file would, the ROM in tables/");

    model::Game opened = openGame(project);
    expect(opened.projectId() == imported.projectId() &&
               opened.components().size() == imported.components().size() &&
               opened.assets().size() == imported.assets().size(),
           "it opens as the project it is");

    // A game repository holds its project one folder down, beside its README and tools: choosing
    // the repository opens the project in it.
    const std::filesystem::path repository = folder.path() / "repo";
    std::filesystem::create_directories(repository / "bootstrap");
    expect(io::writeTextFile(repository / "README.md", "# A game\n"), "written");
    expect(project::projectFolderIn(project) == project, "a project folder is itself");
    expect(project::projectFolderIn(repository) == project,
           "a repository's one project folder is found below it");
    expect(!project::projectFolderIn(repository / "bootstrap"), "a folder without one has none");
    std::filesystem::create_directories(repository / "second" / "project");
    expect(io::writeTextFile(repository / "second" / "project" / "manifest.json", "{}"),
           "written");
    expect(!project::projectFolderIn(repository), "two below it: no guess");
    std::filesystem::remove_all(repository / "second");
    for (std::size_t i = 0; i < opened.components().size(); ++i) {
        expect(opened.components()[i].fields == imported.components()[i].fields &&
                   opened.components()[i].attachments == imported.components()[i].attachments,
               "every component as it was");
    }

    // A repository's own files are not the project's, and a save leaves them alone.
    std::string error;
    std::filesystem::create_directories(project / ".git");
    std::filesystem::create_directories(project / "tools");
    expect(io::writeTextFile(project / "README.md", "# The game\n", &error) &&
               io::writeTextFile(project / ".git" / "HEAD", "ref: refs/heads/main\n", &error) &&
               io::writeTextFile(project / "tools" / "build.sh", "#!/bin/sh\n", &error),
           "foreign files written: " + error);
    model::Game again = openGame(project);
    expect(again.assets().size() == imported.assets().size(), "foreign files are no assets");

    // A file put into the project's media folder by hand is the project's.
    const std::filesystem::path manuals = project / "project" / "media" / "manuals";
    std::filesystem::create_directories(manuals);
    expect(io::writeTextFile(manuals / "notes.md", "# Notes\n"), "a manual written by hand");
    model::Game withManual = openGame(project);
    expect(withManual.assets().size() == imported.assets().size() + 1,
           "a file in the project's media folder is an asset");
    std::filesystem::remove(manuals / "notes.md");

    // A rule's Lua edited in the folder is what the project has.
    const Component* rule = nullptr;
    for (const Component& component : again.components()) {
        if (component.kind == ComponentKind::Rule) {
            rule = &component;
        }
    }
    expect(rule != nullptr, "the game has a rule");
    const std::filesystem::path lua =
        project / "project" / std::string(model::kindFolder(ComponentKind::Rule)) / (rule->id + ".lua");
    expect(io::writeTextFile(lua, "-- edited in the repository\n"), "the rule edited");
    model::Game edited = openGame(project);
    const Component* editedRule = edited.find(rule->id);
    expect(editedRule && editedRule->attachments.at("lua") == "-- edited in the repository\n",
           "the edit is read");

    // What the project no longer has goes; the rest stays.
    const auto removed =
        std::find_if(edited.components().begin(), edited.components().end(),
                     [](const Component& c) { return c.kind == ComponentKind::Switch; });
    expect(removed != edited.components().end(), "the game has a switch");
    const std::string removedId = removed->id;
    const std::string removedFolder = std::string(model::kindFolder(ComponentKind::Switch));
    edited.components().erase(removed);
    saved = project::saveProject(edited, project, options("bob"));
    expect(saved.ok, "saves again: " + saved.error);
    expect(!std::filesystem::exists(project / "project" / removedFolder / (removedId + ".json")),
           "a removed component's file is removed");
    expect(std::filesystem::exists(project / "README.md") &&
               std::filesystem::exists(project / ".git" / "HEAD") &&
               std::filesystem::exists(project / "tools" / "build.sh"),
           "the repository's files stay");
    expect(!std::filesystem::exists(project / "README.md.saving"), "no temporary file is left");
    expect(*io::readTextFile(lua) == "-- edited in the repository\n", "the edited rule is kept");

    // As a project file again, with its assets read from the folder.
    model::Game fromFolder = openGame(project);
    saved = project::saveProject(fromFolder, folder.path() / "game.ppuc", options("bob"));
    expect(saved.ok, "saves as a project file: " + saved.error);
    model::Game zipped = openGame(folder.path() / "game.ppuc");
    expect(zipped.components().size() == edited.components().size() &&
               zipped.assets().size() == imported.assets().size(),
           "the project file has it all");
    io::ZipReader zip(folder.path() / "game.ppuc");
    expect(!zip.contains("README.md") && !zip.contains("tools/build.sh"),
           "but not the repository's files");

    // A folder with other files and no project is not written into.
    const std::filesystem::path occupied = folder.path() / "occupied";
    std::filesystem::create_directories(occupied);
    expect(io::writeTextFile(occupied / "notes.txt", "mine\n"), "an occupied folder");
    saved = project::saveProject(fromFolder, occupied, options("bob"));
    expect(!saved.ok && *io::readTextFile(occupied / "notes.txt") == "mine\n",
           "an occupied folder that is no project is refused");
}

// AGENTS.md and the skills for a game's repository: built in, filled in, AGENTS.md never
// overwritten, the skills again on --update.
// The progress a save reports: the same total throughout, done counting up from 0 by one a
// step, and done == total last. In a project file every asset is a step of its own; a project
// folder writes its local files (the ROM among them) in one step into tables/.
void checkSaveProgress(const std::filesystem::path& path, const std::string& what,
                       const std::string& romStep)
{
    model::Game game = openGame(test::fixture("minimal-game"));
    std::vector<project::SaveProgress> reports;
    project::SaveOptions saving = options("alice");
    saving.progress = [&](const project::SaveProgress& step) { reports.push_back(step); };
    expect(project::saveProject(game, path, saving).ok, what + ": saves");
    expect(reports.size() >= 2, what + ": reports its steps");
    if (reports.size() < 2) {
        return;
    }
    const int total = reports.front().total;
    expect(total > 0 && static_cast<int>(reports.size()) == total + 1,
           what + ": one report a step and one at the end");
    bool counted = true;
    for (std::size_t i = 0; i < reports.size(); ++i) {
        counted = counted && reports[i].total == total && reports[i].done == static_cast<int>(i);
    }
    expect(counted, what + ": the total stays, and done counts every step");
    expect(reports.back().done == total && reports.back().step.empty(), what + ": done last");
    expect(std::any_of(reports.begin(), reports.end(),
                       [&](const project::SaveProgress& step) {
                           return text::render(step.step) == romStep;
                       }),
           what + ": the ROM is written in the step \"" + romStep + "\"");
}

void testSaveProgress()
{
    test::TemporaryFolder folder;
    checkSaveProgress(folder.path() / "minimal.ppuc", "a project file",
                      "Writing pinmame/roms/minimal.zip");
    checkSaveProgress(folder.path() / "minimal", "a project folder",
                      "Writing the machine's local files");
    // Without a listener, nothing is told and the save is the same.
    model::Game game = openGame(test::fixture("minimal-game"));
    expect(project::saveProject(game, folder.path() / "quiet.ppuc", options("alice")).ok,
           "saves without a listener");
}

void testAgentFiles()
{
    const std::vector<project::AgentFile> files = project::agentFiles("Dirty Harry", "Dirty_Harry");
    expect(files.size() == 4 && files[0].path == "AGENTS.md" && !files[0].skill,
           "AGENTS.md and three skills");
    expect(files[0].text.find("PPUC Game: Dirty Harry") != std::string::npos &&
               files[0].text.find("ppuc-config check Dirty_Harry") != std::string::npos &&
               files[0].text.find("{{") == std::string::npos,
           "the title and the project folder filled in");
    for (const project::AgentFile& file : files) {
        if (!file.skill) {
            continue;
        }
        // .claude/skills/<name>/SKILL.md starts with its name in the front matter.
        const std::string name = file.path.substr(15, file.path.size() - 15 - 9);
        expect(file.path.rfind(".claude/skills/", 0) == 0 &&
                   file.text.rfind("---\nname: " + name + "\ndescription: ", 0) == 0,
               "a skill names itself: " + name);
    }
    expect(project::agentFiles("T", "")[0].text.find("ppuc-config check .") != std::string::npos,
           "a project folder that is the repository is \".\"");

    test::TemporaryFolder folder;
    std::filesystem::create_directories(folder.path() / ".git");
    std::filesystem::create_directories(folder.path() / "Game");
    expect(project::repositoryOf(folder.path() / "Game") ==
               std::filesystem::absolute(folder.path()),
           "the repository is the folder with .git");
    expect(io::writeTextFile(folder.path() / "AGENTS.md", "mine"), "an AGENTS.md of the author");
    project::AgentWrite first = project::writeAgentFiles(folder.path(), "T", "Game", false);
    expect(first.ok() && first.written.size() == 3 && first.kept.size() == 1 &&
               io::readTextFile(folder.path() / "AGENTS.md") == std::optional<std::string>("mine"),
           "the skills written, the author's AGENTS.md kept");
    expect(io::writeTextFile(folder.path() / ".claude/skills/add-mode/SKILL.md", "old"), "edited");
    project::AgentWrite again = project::writeAgentFiles(folder.path(), "T", "Game", false);
    expect(again.written.empty() && again.kept.size() == 4, "nothing again without --update");
    project::AgentWrite update = project::writeAgentFiles(folder.path(), "T", "Game", true);
    expect(update.written.size() == 3 &&
               io::readTextFile(folder.path() / ".claude/skills/add-mode/SKILL.md") !=
                   std::optional<std::string>("old") &&
               io::readTextFile(folder.path() / "AGENTS.md") == std::optional<std::string>("mine"),
           "--update writes the skills again, never AGENTS.md");

    // The project folder in its repository, and the window's way of writing them.
    expect(project::projectPathIn(folder.path(), folder.path() / "Game") == "Game" &&
               project::projectPathIn(folder.path(), folder.path()).empty(),
           "the project folder's path in the repository");
    expect(project::hasAgentsFile(folder.path() / "Game"), "the repository has an AGENTS.md");
    test::TemporaryFolder fresh;
    std::filesystem::create_directories(fresh.path() / ".git");
    std::filesystem::create_directories(fresh.path() / "Congo");
    expect(!project::hasAgentsFile(fresh.path() / "Congo"), "a new repository has none");
    const project::AgentWrite written =
        project::writeProjectAgentFiles(fresh.path() / "Congo", "Congo", false);
    const std::optional<std::string> agents = io::readTextFile(fresh.path() / "AGENTS.md");
    expect(written.ok() && written.written.size() == 4 && project::hasAgentsFile(fresh.path() / "Congo") &&
               agents && agents->find("ppuc-config check Congo") != std::string::npos,
           "written into the repository, naming the project folder");

    // What the template tells an agent about the tool as it is now.
    const std::string& text = files[0].text;
    for (const char* part : {"tables/vpx-tables/", "<table>.directb2s", "sound, attract mode",
                             "own pair of wires", "common ground", "WPC GI + 1",
                             "The author's handbook", "The player's handbook",
                             "termination and bias jumpers", "handbook/en/05-wiring.md"}) {
        expect(text.find(part) != std::string::npos, std::string("AGENTS.md says: ") + part);
    }
}

// Where a project's git repository is pushed to, from its .git/config.
void testGitRemote()
{
    using project::webAddress;
    const std::string page = "https://github.com/owner/game";
    expect(webAddress("git@github.com:owner/game.git") == page &&
               webAddress("ssh://git@github.com:22/owner/game.git") == page &&
               webAddress("https://github.com/owner/game.git") == page &&
               webAddress(" https://github.com/owner/game/ ") == page,
           "git's addresses are the repository's page");
    expect(webAddress("https://name:token@github.com/owner/game.git") == page,
           "a token in the address is left out");
    expect(webAddress("").empty() && webAddress("/srv/git/game.git").empty() &&
               webAddress("C:\\git\\game").empty() && webAddress("file:///srv/game.git").empty() &&
               webAddress("https://github.com").empty(),
           "a folder has no page");

    test::TemporaryFolder temporary;
    const std::filesystem::path folder = temporary.path() / "repo" / "Game";
    std::filesystem::create_directories(folder);
    std::filesystem::create_directories(temporary.path() / "repo" / ".git" / "worktrees" / "two");
    io::writeTextFile(temporary.path() / "repo/.git/config",
                      "[core]\n\tbare = false\n[remote \"other\"]\n\turl = https://x.org/a/b\n"
                      "[remote \"origin\"]\n\turl = git@github.com:owner/game.git\n");
    project::ProjectRepository found = project::projectRepository(folder);
    expect(found.webAddress == page && found.folder.filename() == "repo",
           "the repository a project folder is in, and its origin");

    // A linked worktree: .git is a file that names its folder in the repository's .git.
    const std::filesystem::path second = temporary.path() / "second";
    std::filesystem::create_directories(second);
    io::writeTextFile(second / ".git", "gitdir: ../repo/.git/worktrees/two\n");
    io::writeTextFile(temporary.path() / "repo/.git/worktrees/two/commondir", "../..\n");
    expect(project::projectRepository(second).webAddress == page, "a linked worktree's origin");
}

void runProjectFileTests()
{
    testGitRemote();
    testAgentFiles();
    testSaveAndOpen();
    testRuntimePartIsAGameFolder();
    testEditsOutsideTheToolAreNoticed();
    testDistributionHasNoProject();
    testNewerFormatIsRefused();
    testProjectMediaStayInTheProject();
    testProjectFolder();
    testSaveProgress();
}
