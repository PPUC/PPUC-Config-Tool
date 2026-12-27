// Table folders and local files (project/TableFolder.h).

#include "TestSupport.h"

#include <algorithm>
#include <memory>

#include "edit/History.h"
#include "io/Json.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "model/Schema.h"
#include "project/AssetFields.h"
#include "project/ProjectFile.h"
#include "project/TableFolder.h"
#include "project/VariantExport.h"
#include "runtime/GameFolderImport.h"
#include "runtime/Packs.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

using namespace ppucconfig;
using model::ComponentKind;
using test::expect;
using value::Value;

namespace {

namespace fs = std::filesystem;

void apply(model::Game& game, edit::Command command)
{
    edit::History history;
    history.apply(game, std::move(command));
}

void addBytes(model::Game& game, const std::string& path, const std::string& bytes)
{
    model::Asset asset;
    asset.path = path;
    asset.bytes = std::make_shared<const std::string>(bytes);
    game.assets().push_back(std::move(asset));
}

bool hasAsset(const model::Game& game, const std::string& path)
{
    for (const model::Asset& asset : game.assets()) {
        if (asset.path == path) {
            return true;
        }
    }
    return false;
}

void testPaths()
{
    expect(project::isLocalFile("pup/pupvideos/rom/a.mp4") &&
               project::isLocalFile("pinmame/altsound/rom/altsound.csv") &&
               project::isLocalFile("music/a.ogg") && project::isLocalFile("Table.VPX") &&
               project::isLocalFile("Table.directb2s") &&
               project::isLocalFile("pinmame/roms/rom.zip"),
           "packs, music, the table, its backglass and the ROM are local files");
    expect(!project::isLocalFile("rules/a.lua") && !project::isLocalFile("scoreboard/frame.png") &&
               !project::isLocalFile("sub/Table.vpx"),
           "the rules, the scoreboard are not; a table only at the top");
    expect(project::tablePath("pup/pupvideos/rom/a.mp4", "g") == "pupvideos/rom/a.mp4" &&
               project::tablePath("pinmame/roms/rom.zip", "g") == "pinmame/roms/rom.zip" &&
               project::tablePath("music/a.ogg", "g") == "ppuc/g/music/a.ogg" &&
               project::tablePath("ppuc.ini", "g") == "ppuc/g/ppuc.ini",
           "where VPX's plugins look, else in the game folder");
    expect(project::localGamePath("pupvideos/rom/a.mp4", "g") == "pup/pupvideos/rom/a.mp4" &&
               project::localGamePath("ppuc/g/music/a.ogg", "g") == "music/a.ogg" &&
               !project::localGamePath("ppuc/g/ppuc.ini", "g") &&
               project::localGamePath("pinmame/roms/rom.zip", "g") == "pinmame/roms/rom.zip" &&
               !project::localGamePath("ppuc/other/music/a.ogg", "g") &&
               !project::localGamePath("ppuc/g/state/music/a.ogg", "g"),
           "and back, for local files only");
}

void testSaveOpenAndPackage()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    game.game().fields.set("title", Value::string("Minimal"));
    const std::string original = runtime::variants(game).front()->id;
    std::string custom;
    apply(game, edit::addComponent(game, ComponentKind::Variant, game.game().id, &custom));
    apply(game, edit::setField(game, custom, "title", Value::string("Trinity")));
    apply(game, edit::setField(game, custom, "ini.Game.Engine", Value::string("script")));
    apply(game, edit::setField(game, custom, "ini.Game.Rom", Value::string("ppuc_trinity")));
    const std::string own = runtime::variantFilesPrefix(custom);
    addBytes(game, own + "pup/pupvideos/ppuc_trinity/triggers.pup", "triggers");
    addBytes(game, own + "pinmame/altsound/ppuc_trinity/altsound.csv", "csv");
    addBytes(game, own + "ppuc_trinity.vpx", "table");
    addBytes(game, own + "music/theme.ogg", "theme");
    addBytes(game, own + "scoreboard/frame.png", "frame");
    addBytes(game, own + "scoreboard/make_art.py", "print('frame')");
    addBytes(game, "music/machine.ogg", "machine");

    test::TemporaryFolder temporary;
    const fs::path folder = temporary.path() / "Minimal";
    project::SaveOptions saving;
    std::vector<project::SaveProgress> reports;
    saving.progress = [&](const project::SaveProgress& step) { reports.push_back(step); };
    const project::SaveResult saved = project::saveProject(game, folder, saving);
    expect(saved.ok, "the project folder saves: " + saved.error);
    // Every table folder is a step of the save, counted in its total.
    expect(!reports.empty() && static_cast<int>(reports.size()) == reports.front().total + 1 &&
               reports.back().done == reports.back().total,
           "the save reports each of its steps");
    expect(std::count_if(reports.begin(), reports.end(),
                         [](const project::SaveProgress& step) {
                             return step.step.pattern == "Writing the table folder %1";
                         }) == static_cast<long>(runtime::variants(game).size()),
           "a step for each variant's table folder");

    // Nothing local among the project's files.
    expect(!fs::exists(folder / "music") && !fs::exists(folder / "pup") &&
               !fs::exists(folder / "project/media/variants" / custom / "music") &&
               !fs::exists(folder / "project/media/variants" / custom / "ppuc_trinity.vpx"),
           "the local files are not in the project's files");
    const fs::path tables = folder / "tables";
    const fs::path trinity = tables / "minimal-trinity";
    expect(io::readTextFile(tables / ".gitignore").value_or("").find("\n*\n") != std::string::npos,
           "tables/ ignores itself");
    expect(io::readTextFile(trinity / "pupvideos/ppuc_trinity/triggers.pup") == "triggers" &&
               io::readTextFile(trinity / "pinmame/altsound/ppuc_trinity/altsound.csv") ==
                   "csv" &&
               io::readTextFile(trinity / "ppuc_trinity.vpx") == "table" &&
               io::readTextFile(trinity / "ppuc/trinity/music/theme.ogg") == "theme",
           "the variant's local files are in its table folder, where VPX looks");
    expect(io::readTextFile(tables / "shared/music/machine.ogg") == "machine" &&
               io::readTextFile(trinity / "ppuc/trinity/music/machine.ogg") == "machine",
           "the machine's in tables/shared/, and in each game that plays them");
    expect(fs::exists(trinity / "ppuc/trinity/scoreboard/frame.png") &&
               !fs::exists(trinity / "ppuc/trinity/scoreboard/make_art.py") &&
               fs::exists(folder / "project/media/variants" / custom / "scoreboard/make_art.py"),
           "the script that painted a picture stays in the project, out of the game folder");
    expect(fs::exists(trinity / "ppuc/trinity" / runtime::kIniFile) &&
               fs::exists(trinity / "ppuc/trinity" / runtime::kIoBoardsFile),
           "the table folder holds the game folder");
    const io::YamlParseResult sideLoad = io::readYamlFile(trinity / "ppuc_trinity.ppuc.yaml");
    expect(sideLoad.error.empty() &&
               model::textField(sideLoad.document, "game") == "ppuc/trinity" &&
               model::textField(sideLoad.document, "rom") == "ppuc_trinity",
           "and the custom game plays in place of the table's ROM");
    expect(!fs::exists(folder / "project/media/variants" / original / "pinmame"),
           "the ROM is no project file either");
    expect(fs::exists(tables / "minimal/pinmame/roms/minimal.zip") &&
               fs::exists(tables / "minimal/ppuc/minimal" / runtime::kIniFile),
           "the ROM game's table folder: its ROM where PinMAME looks");

    // Opened again: the local files are the project's, each where it was.
    project::OpenResult opened = project::openProject(folder);
    expect(opened.game.has_value(), "the project folder opens");
    model::Game& again = *opened.game;
    expect(hasAsset(again, own + "pup/pupvideos/ppuc_trinity/triggers.pup") &&
               hasAsset(again, own + "ppuc_trinity.vpx") && hasAsset(again, own + "music/theme.ogg") &&
               hasAsset(again, "music/machine.ogg") && !hasAsset(again, own + "music/machine.ogg"),
           "the variant's and the machine's local files, the machine's copy not as the variant's");

    // What a machine and VPX write is kept; a file put there by hand is the project's. A script an
    // earlier export copied into the game folder goes on the next save.
    io::writeTextFile(trinity / "ppuc/trinity/scoreboard/make_marks.py", "an old copy");
    fs::create_directories(trinity / "ppuc/trinity/state");
    io::writeTextFile(trinity / "ppuc/trinity/state/memory.txt", "memory");
    fs::create_directories(trinity / "pinmame/nvram");
    io::writeTextFile(trinity / "pinmame/nvram/ppuc_trinity.nv", "nvram");
    io::writeTextFile(trinity / "pupvideos/ppuc_trinity/intro.mp4", "intro");
    fs::create_directories(trinity / "cache/Trinity");
    io::writeTextFile(trinity / "cache/Trinity/shaders.bin", "cache");
    opened = project::openProject(folder);
    model::Game& third = *opened.game;
    expect(hasAsset(third, own + "pup/pupvideos/ppuc_trinity/intro.mp4"),
           "a file put into the table folder by hand");

    // A local file removed from the project goes from the table folder on save.
    auto& assets = third.assets();
    assets.erase(std::remove_if(assets.begin(), assets.end(),
                                [&](const model::Asset& asset) {
                                    return asset.path ==
                                           own + "pinmame/altsound/ppuc_trinity/altsound.csv";
                                }),
                 assets.end());
    expect(project::saveProject(third, folder, {}).ok, "saved again");
    expect(!fs::exists(trinity / "pinmame/altsound/ppuc_trinity/altsound.csv") &&
               fs::exists(trinity / "pupvideos/ppuc_trinity/intro.mp4") &&
               fs::exists(trinity / "ppuc/trinity/state/memory.txt") &&
               fs::exists(trinity / "pinmame/nvram/ppuc_trinity.nv") &&
               !fs::exists(trinity / "ppuc/trinity/scoreboard/make_marks.py"),
           "removed what the project no longer has, kept the rest");

    // The package: what the table needs, without what playing wrote or what else lies there.
    io::writeTextFile(trinity / "ppuc_trinity.vpx.before-backdrop", "an older table");
    io::writeTextFile(trinity / "ppuc_trinity.info", "VPX's run count");
    io::writeTextFile(trinity / "ppuc/trinity/notes.txt", "a note");
    const fs::path zip = temporary.path() / "Trinity.zip";
    const project::ExportResult package = project::exportTablePackage(third, custom, trinity, zip);
    expect(package.ok, "the table package is written: " + package.error);
    io::ZipReader reader(zip);
    expect(reader.isOpen() && reader.contains("minimal-trinity/ppuc_trinity.vpx") &&
               reader.contains("minimal-trinity/ppuc_trinity.ppuc.yaml") &&
               reader.contains("minimal-trinity/pupvideos/ppuc_trinity/intro.mp4") &&
               reader.contains("minimal-trinity/ppuc/trinity/io-boards.yaml") &&
               reader.contains("minimal-trinity/ppuc/trinity/music/machine.ogg"),
           "the table, its packs and its game, in one folder");
    for (const std::string& name : reader.entryNames()) {
        expect(name.find("/state/") == std::string::npos &&
                   name.find("/nvram/") == std::string::npos &&
                   name.find("/cache/") == std::string::npos &&
                   name.find(".gitignore") == std::string::npos &&
                   name.find(".before-backdrop") == std::string::npos &&
                   name.find(".info") == std::string::npos &&
                   name.find("notes.txt") == std::string::npos &&
                   name.find(".py") == std::string::npos,
               "nothing a machine or VPX wrote, nothing the project does not know: " + name);
    }

    // Without the packs: the table and its game only.
    io::writeTextFile(trinity / "pinmame/altsound/ppuc_trinity/altsound.csv", "csv");
    const project::OpenResult withSound = project::openProject(folder);
    const fs::path smallZip = temporary.path() / "Small.zip";
    expect(withSound.game && project::exportTablePackage(*withSound.game, custom, trinity, smallZip, {},
                                                    project::TablePacks::LeftOut)
                            .ok,
           "the package without packs is written");
    io::ZipReader smallReader(smallZip);
    expect(smallReader.isOpen() && smallReader.contains("minimal-trinity/ppuc_trinity.vpx") &&
               smallReader.contains("minimal-trinity/ppuc_trinity.ppuc.yaml") &&
               smallReader.contains("minimal-trinity/ppuc/trinity/io-boards.yaml") &&
               smallReader.contains("minimal-trinity/ppuc/trinity/music/machine.ogg"),
           "it holds the table and its game");
    for (const std::string& name : smallReader.entryNames()) {
        expect(name.find("/pupvideos/") == std::string::npos &&
                   name.find("/altsound/") == std::string::npos,
               "but no pack: " + name);
    }

    // A ROM game's package: its table folder without the ROM, a manufacturer's.
    const fs::path romZip = temporary.path() / "Minimal.zip";
    const project::ExportResult romPackage =
        project::exportTablePackage(third, original, tables / "minimal", romZip);
    expect(romPackage.ok, "the ROM game's package is written: " + romPackage.error);
    io::ZipReader romReader(romZip);
    expect(romReader.isOpen() && romReader.contains("minimal/ppuc/minimal/" +
                                                    std::string(runtime::kIniFile)),
           "it holds the game folder");
    for (const std::string& name : romReader.entryNames()) {
        expect(name.find("/roms/") == std::string::npos, "but not the ROM: " + name);
    }
}

// A pack that is a folder already, as VPX's table folders keep them.
void testPackFromFolder()
{
    test::TemporaryFolder temporary;
    const fs::path altsound = temporary.path() / "dh_lx2";
    fs::create_directories(altsound / "samples");
    io::writeTextFile(altsound / "altsound.csv", "csv");
    io::writeTextFile(altsound / "samples" / "a.ogg", "a");
    const runtime::PackResult sound =
        runtime::packFromFolder(runtime::PackKind::AltSound, "ppuc_trinity", altsound);
    expect(sound.error.empty() && sound.folder == "pinmame/altsound/ppuc_trinity/" &&
               sound.assets.size() == 2,
           "an AltSound folder goes under the game's ROM name: " + sound.error);
    for (const model::Asset& asset : sound.assets) {
        expect((asset.path == "pinmame/altsound/ppuc_trinity/altsound.csv" ||
                asset.path == "pinmame/altsound/ppuc_trinity/samples/a.ogg") &&
                   fs::exists(asset.sourceFile),
               "its files, read from the folder: " + asset.path);
    }
    const fs::path pup = temporary.path() / "ppuc_trinity";
    fs::create_directories(pup);
    io::writeTextFile(pup / "triggers.pup", "triggers");
    const runtime::PackResult video =
        runtime::packFromFolder(runtime::PackKind::Pup, "ppuc_trinity", pup);
    expect(video.error.empty() && video.folder == "pup/pupvideos/ppuc_trinity/" &&
               video.assets.size() == 1 &&
               video.assets.front().path == "pup/pupvideos/ppuc_trinity/triggers.pup",
           "a PUP folder keeps its name: " + video.error);
}

// Files go into table folders as copies: an edit of one never changes the other.
void testCopies()
{
    test::TemporaryFolder temporary;
    const fs::path source = temporary.path() / "a.mp4";
    io::writeTextFile(source, "video");
    model::Asset asset;
    asset.path = "pup/pupvideos/rom/a.mp4";
    asset.sourceFile = source;
    const fs::path copy = temporary.path() / "table" / "a.mp4";
    expect(project::copyAssetFile(asset, copy) && !fs::equivalent(source, copy) &&
               fs::last_write_time(source) == fs::last_write_time(copy),
           "a copy, not a link, with the source's time");
    expect(project::copyAssetFile(asset, source), "the file itself is left as it is");
    // An older version linked; the next save makes it a copy.
    const fs::path linked = temporary.path() / "linked.mp4";
    fs::create_hard_link(source, linked);
    expect(project::copyAssetFile(asset, linked) && !fs::equivalent(source, linked) &&
               io::readTextFile(linked) == "video",
           "a hard link is replaced by a copy");
    io::writeTextFile(copy, "edited");
    expect(io::readTextFile(source) == "video", "and an edit of the copy stays in the copy");
}

// A variant's backglass alone, with no B2S key of its own: its table folder's ppuc.ini plays it,
// as the machine's export of the variant does -- the file lies at the folder's top, outside the
// game folder, but the game follows from what the variant holds.
void testTableDerivesBackglass()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    const std::string id = runtime::variants(game).front()->id;
    addBytes(game, runtime::variantFilesPrefix(id) + "minimal.directb2s", "backglass");
    const value::Value* ownIni = game.find(id)->fields.find("ini");
    expect(!ownIni || !ownIni->find("Runtime") || !ownIni->find("Runtime")->find("B2S"),
           "the variant has no B2S key of its own");

    test::TemporaryFolder temporary;
    const fs::path table = temporary.path() / "table";
    const project::ExportResult written = project::writeTable(game, id, table);
    expect(written.ok, "the table folder is written");
    const model::Component& variant = *game.find(id);
    const std::string ini = io::readTextFile(table / "ppuc" / project::variantGameName(game, variant) /
                                             runtime::kIniFile)
                                .value_or("");
    expect(io::readTextFile(table / "minimal.directb2s") == "backglass" &&
               ini.find("B2S=true") != std::string::npos,
           "a backglass among the variant's files makes its table play it");
}

// VPX's settings for the table (<Table>.ini, its windows say) are a variant's project file that
// lands beside the table, not in the game folder; ppuc.ini stays the game folder's.
void testTableSettingsBesideTable()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    const std::string id = runtime::variants(game).front()->id;
    addBytes(game, runtime::variantFilesPrefix(id) + "minimal.ini", "[ScoreView]\nScoreViewWidth = 800\n");

    test::TemporaryFolder temporary;
    const fs::path table = temporary.path() / "table";
    expect(project::writeTable(game, id, table).ok, "the table folder is written");
    const std::string gameName = project::variantGameName(game, *game.find(id));
    expect(io::readTextFile(table / "minimal.ini") == "[ScoreView]\nScoreViewWidth = 800\n" &&
               !fs::exists(table / "ppuc" / gameName / "minimal.ini") &&
               fs::exists(table / "ppuc" / gameName / runtime::kIniFile),
           "a table's VPX settings lie beside it, and ppuc.ini stays in the game folder");
    expect(!project::isLocalFile("minimal.ini") && !project::isLocalFile("ppuc.ini"),
           "neither is a local file: the project keeps them");
}

// A custom game with a scoreboard: the table's own settings put PPUC's scoreboard first on VPX's
// Backglass and ScoreView windows, above PUP's and B2S's renderers, which it draws itself. A
// value the project's <Table>.ini sets stays; a game without a scoreboard gets no such line.
void testScoreboardPriorities()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    std::string custom;
    apply(game, edit::addComponent(game, ComponentKind::Variant, game.game().id, &custom));
    apply(game, edit::setField(game, custom, "title", Value::string("Trinity")));
    apply(game, edit::setField(game, custom, "ini.Game.Engine", Value::string("script")));
    apply(game, edit::setField(game, custom, "ini.Game.Rom", Value::string("ppuc_trinity")));
    const std::string own = runtime::variantFilesPrefix(custom);
    addBytes(game, own + "ppuc_trinity.vpx", "table");
    addBytes(game, own + "scoreboard/scoreboard.yaml", "width: 1920\nheight: 1080\n");

    test::TemporaryFolder temporary;
    const fs::path table = temporary.path() / "table";
    expect(project::writeTable(game, custom, table).ok, "the table folder is written");
    const std::string written = io::readTextFile(table / "ppuc_trinity.ini").value_or("");
    expect(written == "[Backglass]\nPriority.PPUC_Scoreboard = 100\n\n"
                      "[ScoreView]\nPriority.PPUC_Scoreboard = 100\n",
           "a table with a scoreboard ranks it first on both windows:\n" + written);
    expect(project::writeTable(game, custom, table).ok &&
               io::readTextFile(table / "ppuc_trinity.ini") == written,
           "written again, the same");

    // The project's own <Table>.ini: its windows stay, a priority it sets too.
    addBytes(game, own + "ppuc_trinity.ini",
             "[Backglass]\nBackglassOutput = 2\nPriority.PPUC_Scoreboard = 7\n");
    test::TemporaryFolder again;
    const fs::path other = again.path() / "table";
    expect(project::writeTable(game, custom, other).ok, "written with the project's INI");
    const std::string merged = io::readTextFile(other / "ppuc_trinity.ini").value_or("");
    expect(merged == "[Backglass]\nBackglassOutput = 2\nPriority.PPUC_Scoreboard = 7\n\n"
                     "[ScoreView]\nPriority.PPUC_Scoreboard = 100\n",
           "the author's priority stays, the missing one is added:\n" + merged);

    // The ROM variant: no scoreboard of the plugin's, no priority.
    const std::string original = runtime::variants(game).front()->id;
    addBytes(game, runtime::variantFilesPrefix(original) + "minimal.vpx", "table");
    test::TemporaryFolder rom;
    expect(project::writeTable(game, original, rom.path() / "table").ok, "the ROM variant's table");
    expect(!fs::exists(rom.path() / "table" / "minimal.ini"), "gets no INI of its own");
}

// A table folder is named for the machine's title, the variant's and its ROM; renamed, the folder
// moves with the variant's local files, and its index entry follows. The title edited in
// project/game.json (as ppuc-config save sees it), or in the tool.
void testRenamedTableFolder()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    const std::string id = runtime::variants(game).front()->id;
    const std::string own = runtime::variantFilesPrefix(id);
    addBytes(game, own + "minimal.directb2s", "backglass");
    addBytes(game, own + "music/theme.ogg", "theme");
    // As the import of a game folder with a backglass sets it.
    apply(game, edit::setField(game, id, "ini.Runtime.B2S", Value::string("true")));

    test::TemporaryFolder temporary;
    const fs::path folder = temporary.path() / "Minimal";
    expect(project::saveProject(game, folder, {}).ok, "the project saves");
    const fs::path tables = folder / "tables";
    // Where the variant's table folder and its game folder are for the game as it is.
    auto names = [&](const model::Game& of) {
        const model::Component& variant = *of.find(id);
        return std::make_pair(project::tableFolderName(of, variant),
                              project::variantGameName(of, variant));
    };
    auto expectAt = [&](const model::Game& of, const std::string& what) {
        const auto [name, gameName] = names(of);
        const fs::path table = tables / name;
        expect(fs::exists(table / "pinmame/roms/minimal.zip") &&
                   io::readTextFile(table / "minimal.directb2s") == "backglass" &&
                   io::readTextFile(table / "ppuc" / gameName / "music/theme.ogg") == "theme",
               what + ": the variant's local files are in " + name);
        expect(io::readTextFile(table / "ppuc" / gameName / runtime::kIniFile)
                       .value_or("")
                       .find("B2S=true") != std::string::npos,
               what + ": the game plays its backglass");
        const std::string index = io::readTextFile(tables / ".index.json").value_or("");
        expect(index.find("minimal.directb2s") != std::string::npos &&
                   index.find("pinmame/roms/minimal.zip") != std::string::npos,
               what + ": the index keeps them");
        return table;
    };
    fs::path before = expectAt(game, "saved");
    fs::create_directories(before / "pinmame/nvram");
    io::writeTextFile(before / "pinmame/nvram/minimal.nv", "nvram");

    // The title set in project/game.json, as ppuc-config save sees it: the open finds the files
    // in the folder the last save wrote.
    auto setTitleOnDisk = [&](const std::string& title, bool dropIds) {
        const fs::path file = folder / "project/game.json";
        io::YamlParseResult parsed = io::parseJson(io::readTextFile(file).value_or(""));
        value::Value* fields = parsed.document.find("fields");
        expect(fields && fields->isMap(), "game.json has fields");
        fields->set("title", Value::string(title));
        io::writeTextFile(file, io::writeJson(parsed.document));
        if (dropIds) {
            // As a save before the index knew the variants wrote it.
            io::YamlParseResult index =
                io::parseJson(io::readTextFile(tables / ".index.json").value_or(""));
            index.document.remove("variants");
            io::writeTextFile(tables / ".index.json", io::writeJson(index.document));
        }
    };
    auto renamed = [&](const std::string& title, bool dropIds, const std::string& what) {
        setTitleOnDisk(title, dropIds);
        project::OpenResult opened = project::openProject(folder);
        expect(opened.game.has_value() && hasAsset(*opened.game, own + "minimal.directb2s") &&
                   hasAsset(*opened.game, own + "pinmame/roms/minimal.zip") &&
                   hasAsset(*opened.game, own + "music/theme.ogg"),
               what + ": opens with its local files");
        expect(project::saveProject(*opened.game, folder, {}).ok, what + ": saves");
        const fs::path table = expectAt(*opened.game, what);
        expect(table != before && !fs::exists(before), what + ": the old folder is gone");
        expect(io::readTextFile(table / "pinmame/nvram/minimal.nv") == "nvram",
               what + ": what playing wrote moved too");
        before = table;
        return std::move(*opened.game);
    };
    renamed("Time Warp", true, "titled, from an index without ids");
    model::Game edited = renamed("Time Warp 2", false, "retitled");

    // The variant's ROM set in the tool: the table folder and its game folder are named anew.
    const std::string oldGame = names(edited).second;
    apply(edited, edit::setField(edited, id, "ini.Game.Rom", Value::string("minimal_l2")));
    expect(project::saveProject(edited, folder, {}).ok, "saved with the variant's ROM");
    const fs::path rom = expectAt(edited, "the variant's ROM");
    expect(rom != before && !fs::exists(before) &&
               io::readTextFile(rom / "pinmame/nvram/minimal.nv") == "nvram" &&
               names(edited).second != oldGame && !fs::exists(rom / "ppuc" / oldGame),
           "the variant's ROM: the folder and its game folder moved");
    project::OpenResult opened = project::openProject(folder);
    expect(opened.game.has_value() && hasAsset(*opened.game, own + "minimal.directb2s") &&
               hasAsset(*opened.game, own + "music/theme.ogg"),
           "and opens with them");
    expect(io::readTextFile(tables / ".index.json").value_or("").find(id) != std::string::npos,
           "the index knows the variant's table folder by its id");
}

} // namespace

void writeFile(const fs::path& path, const std::string& text)
{
    fs::create_directories(path.parent_path());
    expect(io::writeTextFile(path, text), "written: " + path.string());
}

// The VPX table a project takes its playfield from: copied into it, or referenced where it is,
// and taken along or embedded when the project is saved to a new place.
void testVpxTables()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    const std::string variant = runtime::variants(game).front()->id;
    test::TemporaryFolder temporary;
    const fs::path downloads = temporary.path() / "Downloads";
    const fs::path congo = downloads / "Congo (Williams 1995).vpx";
    const fs::path other = downloads / "other" / "Congo (Williams 1995).vpx";
    writeFile(congo, "the table");
    writeFile(other, "another table");
    const fs::path folder = temporary.path() / "Congo";
    fs::create_directories(folder);

    // Values: relative in the project, absolute elsewhere.
    expect(project::projectBase(folder) == folder &&
               project::projectBase(temporary.path() / "Congo.ppuc") == temporary.path(),
           "a project's folder, or the folder of its file");
    expect(project::tableValue(congo, folder) == congo.generic_string() &&
               project::tableValue(folder / "tables/vpx-tables/a.vpx", folder) == "tables/vpx-tables/a.vpx" &&
               project::tableValue(congo, std::nullopt) == congo.generic_string(),
           "a table's value: relative in the project, absolute outside it");
    expect(project::tableFile("tables/a.vpx", folder) == folder / "tables/a.vpx" &&
               !project::tableFile("tables/a.vpx", std::nullopt) &&
               project::tableFile(congo.generic_string(), std::nullopt) == congo,
           "and back to a file");

    // Copied into the project: into tables/vpx-tables/, which git ignores.
    text::Message error;
    const std::optional<fs::path> copy = project::copyTableIntoProject(congo, folder, &error);
    expect(copy && *copy == folder / "tables" / "vpx-tables" / "Congo (Williams 1995).vpx" &&
               io::readTextFile(*copy) == "the table" && fs::exists(folder / "tables" / ".gitignore") &&
               project::isCopiedTable(*copy, folder) && !project::isCopiedTable(congo, folder),
           "a table copied into the project, beside nothing in git");
    expect(project::copyTableIntoProject(congo, folder) == copy &&
               project::copyTableIntoProject(*copy, folder) == copy,
           "the same table again: the copy there");
    const std::optional<fs::path> second = project::copyTableIntoProject(other, folder);
    expect(second && second->filename() == "Congo (Williams 1995) (2).vpx" &&
               io::readTextFile(*second) == "another table",
           "another table of the name: a copy of its own");
    expect(!project::copyTableIntoProject(downloads / "missing.vpx", folder, &error) &&
               !error.pattern.empty(),
           "a table not found is not copied");

    // The machine's a copy, the variant's a reference.
    apply(game, edit::setField(game, game.game().id, "vpxTable",
                               Value::string(project::tableValue(*copy, folder))));
    apply(game, edit::setField(game, variant, "vpxTable", Value::string(project::tableValue(congo, folder))));
    std::vector<project::TableReference> references = project::tableReferences(game, folder);
    expect(references.size() == 2 && references[0].inProject && references[0].found &&
               !references[1].inProject && references[1].found,
           "the machine's table in the project, the variant's referenced");

    // Saved to a new place: the copy goes along; the reference stays, or is embedded.
    const fs::path moved = temporary.path() / "Projects" / "Moved.ppuc";
    project::TableMove move = project::moveTables(game, folder, moved, false);
    expect(move.errors.empty() && move.values.size() == 1 && move.values[0].id == game.game().id &&
               move.values[0].value == "Moved tables/vpx-tables/Congo (Williams 1995).vpx" &&
               io::readTextFile(temporary.path() / "Projects/Moved tables/vpx-tables/Congo (Williams 1995).vpx") ==
                   "the table",
           "the project's copy goes along, the reference stays");
    move = project::moveTables(game, folder, moved, true);
    expect(move.errors.empty() && move.values.size() == 2 && move.values[1].id == variant &&
               move.values[1].value == "Moved tables/vpx-tables/Congo (Williams 1995).vpx",
           "embedded, the referenced table is a copy in the new place (the same table, once)");
    // Never saved: a relative value has no file yet; an absolute one is embedded.
    apply(game, edit::setField(game, game.game().id, "vpxTable", std::nullopt));
    const fs::path fresh = temporary.path() / "Fresh";
    move = project::moveTables(game, std::nullopt, fresh, true);
    expect(move.errors.empty() && move.values.size() == 1 &&
               move.values[0].value == "tables/vpx-tables/Congo (Williams 1995).vpx" &&
               fs::exists(fresh / "tables/vpx-tables/Congo (Williams 1995).vpx"),
           "a project saved the first time embeds what it references");
    // A table in a variant's table folder: the save writes it there.
    apply(game, edit::setField(game, variant, "vpxTable", Value::string("tables/minimal/minimal.vpx")));
    move = project::moveTables(game, folder, temporary.path() / "Third", false);
    expect(move.values.empty() && move.errors.empty(),
           "a table in a table folder: the same relative path in the new place");
}

// The B2S backglass: the variant's field, else its own <Table>.directb2s, else the machine's
// field; written beside each table under the table's name, as VPX finds it, B2S on.
void testBackglass()
{
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    const std::string id = runtime::variants(game).front()->id;
    addBytes(game, runtime::variantFilesPrefix(id) + "minimal.vpx", "table");
    test::TemporaryFolder temporary;
    const fs::path machine = temporary.path() / "Downloads" / "Original.directb2s";
    const fs::path own = temporary.path() / "Downloads" / "Custom.directb2s";
    writeFile(machine, "machine's backglass");
    writeFile(own, "variant's backglass!");
    expect(!project::backglassOf(game, id, std::nullopt), "no backglass without a field");

    apply(game, edit::setField(game, game.game().id, "directb2s", Value::string(machine.generic_string())));
    expect(project::backglassOf(game, id, std::nullopt) == machine, "the machine's for a variant without one");
    const fs::path table = temporary.path() / "table";
    std::vector<std::string> written;
    expect(project::writeTable(game, id, table, &written).ok, "the table folder is written");
    const std::string ini = io::readTextFile(table / "ppuc" / project::variantGameName(game, *game.find(id)) /
                                             runtime::kIniFile)
                                .value_or("");
    expect(io::readTextFile(table / "minimal.directb2s") == "machine's backglass" &&
               std::find(written.begin(), written.end(), "minimal.directb2s") != written.end() &&
               ini.find("B2S=true") != std::string::npos,
           "beside the table under its name, B2S on");

    apply(game, edit::setField(game, id, "directb2s", Value::string(own.generic_string())));
    expect(project::writeTable(game, id, table).ok &&
               io::readTextFile(table / "minimal.directb2s") == "variant's backglass!",
           "the variant's field before the machine's");
    apply(game, edit::setField(game, id, "directb2s", std::nullopt));
    addBytes(game, runtime::variantFilesPrefix(id) + "minimal.directb2s", "its own file");
    expect(!project::backglassOf(game, id, std::nullopt) && project::writeTable(game, id, table).ok &&
               io::readTextFile(table / "minimal.directb2s") == "its own file",
           "a .directb2s among the variant's files before the machine's field");

    // Relative to the project, and along on Save As as the VPX table.
    const fs::path folder = temporary.path() / "Project";
    const std::optional<fs::path> copy = project::copyTableIntoProject(machine, folder);
    apply(game, edit::setField(game, game.game().id, "directb2s",
                               Value::string(project::tableValue(*copy, folder))));
    expect(project::tableFile(model::textField(game.game().fields, "directb2s"), folder) == *copy,
           "a copy in the project, relative to it");
    const project::TableMove move = project::moveTables(game, folder, temporary.path() / "Moved", false);
    expect(move.values.empty() && move.errors.empty() &&
               fs::exists(temporary.path() / "Moved/tables/vpx-tables/Original.directb2s"),
           "the project's backglass goes along on Save As, its relative path the same");
    const project::TableMove asFile = project::moveTables(game, folder, temporary.path() / "Moved.ppuc", false);
    expect(asFile.values.size() == 1 && asFile.values[0].key == "directb2s" &&
               asFile.values[0].value == "Moved tables/vpx-tables/Original.directb2s",
           "beside a project file, the backglass's new path");
}

// The files a machine plays with, one way for all five kinds (project/AssetFields.h): the
// machine's default, a variant's own or none, written where the variant's own files would be.
void testAssetFields()
{
    using project::AssetKind;
    using project::AssetSource;
    runtime::ImportResult imported = runtime::importGameFolder(test::fixture("minimal-game"));
    expect(imported.game.has_value(), "the minimal game imports");
    model::Game game = std::move(*imported.game);
    // The fixture's own ROM file is its variant's; this test brings its own.
    auto& assets = game.assets();
    assets.erase(std::remove_if(assets.begin(), assets.end(),
                                [](const model::Asset& a) { return a.path.find("pinmame/") != std::string::npos; }),
                 assets.end());
    const std::string rom = runtime::variants(game).front()->id;
    std::string custom;
    apply(game, edit::addComponent(game, ComponentKind::Variant, game.game().id, &custom));
    apply(game, edit::setField(game, custom, "ini.Game.Engine", Value::string("script")));
    apply(game, edit::setField(game, custom, "ini.Game.Rom", Value::string("ppuc_custom")));

    test::TemporaryFolder temporary;
    const fs::path downloads = temporary.path() / "Downloads";
    writeFile(downloads / "minimal_v2.zip", "the ROM");
    writeFile(downloads / "altsound" / "altsound.csv", "csv");
    writeFile(downloads / "altsound" / "samples" / "a.wav", "wav");
    writeFile(downloads / "altsound" / ".DS_Store", "finder");
    writeFile(downloads / "pup" / "triggers.pup", "pup");

    // Nothing set: the ROM variant has none; a custom game no ROM by default.
    expect(project::resolveAsset(game, rom, AssetKind::Rom, std::nullopt).source == AssetSource::None &&
               project::resolveAsset(game, custom, AssetKind::Rom, std::nullopt).source == AssetSource::Deactivated,
           "no ROM yet; a custom game none");
    expect(project::romProblem(game, rom, std::nullopt).has_value() &&
               !project::romProblem(game, custom, std::nullopt),
           "a ROM variant without a ROM is told so");

    // The machine's defaults: a ROM named otherwise, an AltSound pack's folder.
    apply(game, edit::setField(game, game.game().id, "romFile", Value::string((downloads / "minimal_v2.zip").generic_string())));
    apply(game, edit::setField(game, game.game().id, "altsoundPack", Value::string((downloads / "altsound").generic_string())));
    const project::ResolvedAsset romFile = project::resolveAsset(game, rom, AssetKind::Rom, std::nullopt);
    expect(romFile.source == AssetSource::MachineField && romFile.found, "the machine's ROM for the ROM variant");
    const std::optional<text::Message> mismatch = project::romProblem(game, rom, std::nullopt);
    expect(mismatch && mismatch->pattern.find("PinMAME looks") != std::string::npos,
           "a ROM file not named after the ROM is told so");
    const model::Game written = project::withAssetFields(game, rom, std::nullopt);
    auto has = [](const model::Game& g, const std::string& path) {
        return std::any_of(g.assets().begin(), g.assets().end(),
                           [&](const model::Asset& a) { return a.path == path; });
    };
    const std::string prefix = runtime::variantFilesPrefix(rom);
    expect(has(written, prefix + "pinmame/roms/minimal.zip") &&
               has(written, prefix + "pinmame/altsound/minimal/altsound.csv") &&
               has(written, prefix + "pinmame/altsound/minimal/samples/a.wav") &&
               !has(written, prefix + "pinmame/altsound/minimal/.DS_Store") && !has(game, prefix + "pinmame/roms/minimal.zip"),
           "the ROM under the ROM's name, the pack's files below its name, the project unchanged");

    // Written: the table folder and the game folder have them where ppuc and PinMAME look.
    const fs::path table = temporary.path() / "table";
    expect(project::writeTable(game, rom, table).ok, "the ROM variant's table folder");
    const std::string ini = io::readTextFile(table / "ppuc" / project::variantGameName(game, *game.find(rom)) /
                                             runtime::kIniFile).value_or("");
    expect(io::readTextFile(table / "pinmame/roms/minimal.zip") == "the ROM" &&
               io::readTextFile(table / "pinmame/altsound/minimal/altsound.csv") == "csv" &&
               ini.find("AltSound=true") != std::string::npos,
           "the ROM and the AltSound pack in the table folder, AltSound on");
    const fs::path gameFolder = temporary.path() / "game";
    expect(project::exportVariant(game, rom, gameFolder).ok &&
               io::readTextFile(gameFolder / "pinmame/roms/minimal.zip") == "the ROM",
           "and in the game folder for the machine");

    // A variant deactivates the pack; its own PUP files win over the machine's folder.
    apply(game, edit::setField(game, rom, "altsoundPack", Value::boolean(false)));
    expect(project::resolveAsset(game, rom, AssetKind::AltSoundPack, std::nullopt).source == AssetSource::Deactivated,
           "deactivated");
    apply(game, edit::setField(game, game.game().id, "pupPack", Value::string((downloads / "pup").generic_string())));
    addBytes(game, prefix + "pup/pupvideos/minimal/own.pup", "own");
    expect(project::resolveAsset(game, rom, AssetKind::PupPack, std::nullopt).source == AssetSource::VariantFiles,
           "the variant's own pack before the machine's");
    const fs::path second = temporary.path() / "second";
    expect(project::writeTable(game, rom, second).ok, "written again");
    const std::string secondIni = io::readTextFile(second / "ppuc" / project::variantGameName(game, *game.find(rom)) /
                                                   runtime::kIniFile).value_or("");
    expect(!fs::exists(second / "pinmame/altsound") && secondIni.find("AltSound=true") == std::string::npos &&
               fs::exists(second / "pupvideos/minimal/own.pup") && !fs::exists(second / "pupvideos/minimal/triggers.pup"),
           "a deactivated pack not written, nor said; the variant's own PUP pack alone");

    // The custom game inherits the machine's packs, and a ROM only when it names one.
    expect(project::resolveAsset(game, custom, AssetKind::PupPack, std::nullopt).source == AssetSource::MachineField,
           "the custom game inherits the PUP pack");
    const model::Game customWritten = project::withAssetFields(game, custom, std::nullopt);
    const std::string customPrefix = runtime::variantFilesPrefix(custom);
    expect(has(customWritten, customPrefix + "pup/pupvideos/ppuc_custom/triggers.pup") &&
               !has(customWritten, customPrefix + "pinmame/roms/ppuc_custom.zip"),
           "below its own ROM name, without a ROM");

    // Save As: a pack's folder copied into the project, a deactivated one left as it is.
    const fs::path folder = temporary.path() / "Project";
    const project::TableMove move = project::moveTables(game, std::nullopt, folder, true);
    bool pupMoved = false;
    for (const project::TableMove::Change& change : move.values) {
        pupMoved = pupMoved || (change.key == "pupPack" && change.value == "tables/vpx-tables/pup");
        expect(change.id != rom || change.key != "altsoundPack", "false is no path to move");
    }
    expect(move.errors.empty() && pupMoved && fs::exists(folder / "tables/vpx-tables/pup/triggers.pup"),
           "a pack's folder embedded on Save As");
}

void runTableFolderTests()
{
    testPaths();
    testCopies();
    testPackFromFolder();
    testSaveOpenAndPackage();
    testTableDerivesBackglass();
    testTableSettingsBesideTable();
    testScoreboardPriorities();
    testRenamedTableFolder();
    testVpxTables();
    testBackglass();
    testAssetFields();
}
