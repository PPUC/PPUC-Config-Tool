#include "TestSupport.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "project/KitAddons.h"
#include "project/ProjectFile.h"
#include "project/VariantExport.h"
#include "runtime/GameFolderImport.h"
#include "runtime/Variants.h"
#include "validate/Validation.h"

using namespace ppucconfig;
using test::expect;

namespace {

bool hasAsset(const model::Game& game, const std::string& path)
{
    for (const model::Asset& asset : game.assets()) {
        if (asset.path == path) {
            return true;
        }
    }
    return false;
}

void writeAddon(const std::filesystem::path& folder, const std::string& version, int kit)
{
    std::filesystem::create_directories(folder);
    expect(io::writeTextFile(folder / "addon.yaml",
                             "name: test\nversion: " + version +
                                 "\ntitle: A test\nauthor: Someone\nlicense: MIT\nrequires:\n  kit: " +
                                 std::to_string(kit) + "\n"),
           "write addon.yaml");
    expect(io::writeTextFile(folder / "0200-test.lua", "kit.test = {}\n"), "write the Lua");
    expect(io::writeTextFile(folder / "README.md", "# test\n"), "write the readme");
    expect(io::writeTextFile(folder / ".DS_Store", "junk"), "write junk");
}

bool usesTest(const model::Game& game, const std::string& variantId)
{
    const model::Component* variant = game.find(variantId);
    const std::vector<std::string> names =
        variant ? project::variantKitAddons(*variant) : std::vector<std::string>();
    return names == std::vector<std::string>{"test"};
}

void testAddUpdateRemove()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game& game = *imported.game;
    const model::Component* defaultVariant = runtime::defaultVariant(game);
    expect(defaultVariant != nullptr, "a variant");
    const std::string variantId = defaultVariant ? defaultVariant->id : std::string();

    test::TemporaryFolder folder;
    writeAddon(folder.path() / "test", "1.0.0", 1);
    project::KitAddonResult added =
        project::addKitAddon(game, folder.path() / "test", game.find(variantId), 1);
    expect(added.ok, "the add-on is added: " + text::render(added.error));
    expect(added.replaced.empty(), "new to the project");
    expect(added.addon.files == std::vector<std::string>{"0200-test.lua", "README.md", "addon.yaml"},
           "its files, without the junk");
    expect(hasAsset(game, "project/media/addons/test/0200-test.lua"), "kept as project media");
    expect(usesTest(game, variantId), "and named in the variant");
    const std::optional<project::KitAddon> held = project::projectKitAddon(game, "test");
    expect(held && held->version == "1.0.0" && held->license == "MIT" && held->requiresKit == 1,
           "read back from the project");

    // The variant's game folder carries it at addons/<name>/.
    const model::Game resolved = runtime::resolveVariant(game, variantId);
    expect(hasAsset(resolved, "addons/test/0200-test.lua") &&
               hasAsset(resolved, "addons/test/addon.yaml"),
           "in the variant's game folder");

    // A newer version from a zip, its files in one folder.
    {
        io::ZipWriter zip(folder.path() / "test.zip");
        expect(zip.add("test-1.1.0/addon.yaml", "name: test\nversion: 1.1.0\nrequires: {kit: 1}\n") &&
                   zip.add("test-1.1.0/0200-test.lua", "kit.test = {v = 2}\n") && zip.finish(),
               "write the zip");
    }
    added = project::addKitAddon(game, folder.path() / "test.zip", nullptr, 1);
    expect(added.ok && added.replaced == "1.0.0" && added.addon.version == "1.1.0",
           "an update says what it replaced: " + text::render(added.error));
    expect(!hasAsset(game, "project/media/addons/test/README.md"), "the old files go");

    // Refused: a newer kit needed, no manifest, no Lua.
    writeAddon(folder.path() / "newer", "2.0.0", 2);
    expect(!project::addKitAddon(game, folder.path() / "newer", nullptr, 1).ok, "needs kit 2");
    std::filesystem::create_directories(folder.path() / "bare");
    expect(io::writeTextFile(folder.path() / "bare" / "x.lua", "-- x\n"), "write");
    expect(!project::addKitAddon(game, folder.path() / "bare", nullptr, 1).ok, "no addon.yaml");

    // Removed only once no variant names it.
    text::Message error;
    expect(!project::removeKitAddon(game, "test", error) && !error.empty(), "still in use");
    project::setVariantKitAddon(*game.find(variantId), "test", false);
    expect(project::removeKitAddon(game, "test", error), "removed");
    expect(!project::projectKitAddon(game, "test"), "gone");
}

void testSaveExportAndCheck()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game& game = *imported.game;
    const std::string variantId = runtime::defaultVariant(game)->id;
    test::TemporaryFolder folder;
    writeAddon(folder.path() / "addon", "1.0.0", 1);
    expect(project::addKitAddon(game, folder.path() / "addon", game.find(variantId)).ok, "added");

    // Saved into a project folder and opened again: kept in project/media/addons/.
    const std::filesystem::path projectFolder = folder.path() / "Game";
    project::SaveOptions options;
    options.author = "tests";
    expect(project::saveProject(game, projectFolder, options).ok, "saved");
    expect(std::filesystem::exists(projectFolder / "project" / "media" / "addons" / "test" /
                                   "0200-test.lua"),
           "a file of the project folder");
    project::OpenResult opened = project::openProject(projectFolder);
    expect(opened.game && project::projectKitAddon(*opened.game, "test"), "opened again");

    // The variant's export carries it, as ppuc loads it.
    const std::filesystem::path exported = folder.path() / "export";
    expect(project::exportVariant(*opened.game, variantId, exported).ok, "exported");
    expect(std::filesystem::exists(exported / "addons" / "test" / "0200-test.lua") &&
               std::filesystem::exists(exported / "addons" / "test" / "addon.yaml"),
           "in the exported game folder");
    const io::YamlParseResult gameYaml = io::readYamlFile(exported / "game.yaml");
    const value::Value* list = gameYaml.document.find("kitAddons");
    expect(list && list->isList() && list->items().size() == 1 &&
               list->items().front().text() == "test",
           "and named in its game.yaml");

    // A variant naming an add-on the project lacks is an error.
    project::setVariantKitAddon(*opened.game->find(variantId), "nowhere", true);
    bool found = false;
    for (const validate::Issue& issue : validate::validate(*opened.game)) {
        found = found || (issue.field == "gameYaml.kitAddons" &&
                          issue.message.find("nowhere") != std::string::npos);
    }
    expect(found, "a missing add-on is reported");

    expect(project::kitVersion(folder.path()) == 0, "no kit.yaml: level 0");
    expect(io::writeTextFile(folder.path() / "kit.yaml", "version: 3\n"), "write kit.yaml");
    expect(project::kitVersion(folder.path()) == 3, "the kit's level");
}

} // namespace

void runKitAddonsTests()
{
    testAddUpdateRemove();
    testSaveExportAndCheck();
}
