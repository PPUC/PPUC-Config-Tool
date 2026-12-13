// The pack editors' core: CSV files kept as written (io/Csv), PUP packs (runtime/PupPack) and
// AltSound packs (runtime/AltSoundPack).

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>

#include "TestSupport.h"
#include "io/Csv.h"
#include "runtime/AltSoundPack.h"
#include "runtime/PupPack.h"

namespace ppucconfig::test {

namespace {

model::Asset bytesAsset(const std::string& path, const std::string& bytes)
{
    model::Asset asset;
    asset.path = path;
    asset.bytes = std::make_shared<const std::string>(bytes);
    return asset;
}

std::string text(const model::Asset& asset)
{
    return asset.bytes ? *asset.bytes : std::string();
}

bool hasIssue(const std::vector<runtime::PackIssue>& issues, const std::string& part,
              bool error)
{
    return std::any_of(issues.begin(), issues.end(), [&](const runtime::PackIssue& issue) {
        return issue.error == error && text::render(issue.text).find(part) != std::string::npos;
    });
}

void testCsvKeepsWhatItDoesNotChange()
{
    const std::string written = "ID,Name ,\"Note\"\r\n"
                                "1, \"a, b\" ,x\r\n"
                                "# a comment\r\n"
                                "\r\n"
                                "2,\"c\",\"y\"";
    io::Csv csv = io::parseCsv(written);
    expect(csv.crlf && !csv.finalNewline, "the CSV's line ending and last line are seen");
    expect(csv.rows().size() == 2, "comment and blank lines are no rows");
    expect(csv.lines[0].fields[1] == " a, b ", "a comma in quotes stays in its field");
    expect(csv.column("note") == 2, "a column is found by its name, case ignored");
    expect(io::writeCsv(csv) == written, "an unchanged CSV is written as it was read");

    csv.lines[3].set(1, "d");
    csv.lines[0].set(2, "z,w");
    const std::string changed = io::writeCsv(csv);
    expect(changed == "ID,Name ,\"Note\"\r\n"
                      "1,\" a, b \",\"z,w\"\r\n"
                      "# a comment\r\n"
                      "\r\n"
                      "2,\"d\",\"y\"",
           "a changed line keeps its fields' quotes, a comma is quoted: " + changed);

    io::CsvLine added;
    added.fields = {"3", "e", "f"};
    csv.lines.push_back(added);
    expect(io::writeCsv(csv).find("\r\n3,\"e\",f") != std::string::npos,
           "a new line quotes the fields its columns mostly quote");
}

void testCsvEncodings()
{
    const std::string cp1252 = "A,B\n1,\"Caf\xE9 \x80\"\n";
    io::Csv csv = io::parseCsv(cp1252);
    expect(csv.windows1252, "a file that is no UTF-8 is read as Windows-1252");
    expect(csv.lines[0].fields[1] == "Caf\xC3\xA9 \xE2\x82\xAC", "its fields are UTF-8");
    expect(io::writeCsv(csv) == cp1252, "and it is written as it was");
    csv.lines[0].set(1, csv.lines[0].fields[1] + "!");
    expect(io::writeCsv(csv) == "A,B\n1,\"Caf\xE9 \x80!\"\n",
           "a changed line goes back to Windows-1252");

    const std::string bom = "\xEF\xBB\xBFX,Y\n1,2\n";
    expect(io::writeCsv(io::parseCsv(bom)) == bom, "a byte order mark is kept");
    expect(io::isUtf8("\xC3\xA9") && !io::isUtf8("\xC3") && !io::isUtf8("\xE9"),
           "UTF-8 is told from other bytes");
}

std::vector<model::Asset> pupAssets()
{
    const std::string folder = "pup/pupvideos/test/";
    return {
        bytesAsset(folder + "Screens.pup",
                   "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\n"
                   "2,\"Backglass\",\"\",\"\",0,\"Show\",100,\"\"\n"
                   "10,\"Scene\",\"\",\"\",0,\"Show\",100,\"2,17.188,10.741,65.521,65.556\"\n"),
        bytesAsset(folder + "playlists.pup",
                   "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\n"
                   "10,\"intro\",\"The intro\",1,0,100,1\n"
                   "10,\"gone\",\"No folder\",1,0,100,1\n"),
        bytesAsset(folder + "triggers.pup",
                   "ID,Active,Descript,Trigger,ScreenNum,PlayList,PlayFile,Volume,Priority,"
                   "Length,Counter,RestSeconds,Loop,Defaults\n"
                   "1,1,\"Power on\",\"D0\",10,\"intro\",\"intro.mp4\",100,1,0,0,0,\"Loop\",\"\"\n"
                   "2,1,\"Attract\",\"D500\",10,\"Intro\",\"INTRO.mp4\",100,1,0,0,0,\"Loop\",\"\"\n"
                   "3,1,\"Missing\",\"D500\",10,\"intro\",\"none.mp4\",100,1,0,0,0,\"Loop\",\"\"\n"
                   "4,1,\"Lost\",\"D501\",10,\"nowhere\",\"\",100,1,0,0,0,\"Loop\",\"\"\n"
                   "5,1,\"Off screen\",\"D502\",7,\"intro\",\"\",100,1,0,0,0,\"Loop\",\"\"\n"
                   "6,0,\"Inactive\",\"D0\",99,\"nowhere\",\"\",100,1,0,0,0,\"Loop\",\"\"\n"),
        bytesAsset(folder + "intro/intro.mp4", "video"),
        bytesAsset(folder + "intro/deeper/other.mp4", "video"),
        bytesAsset("pup/pupvideos/other/triggers.pup", "not this pack"),
    };
}

void testPupPack()
{
    const std::string folder = "pup/pupvideos/test/";
    runtime::PupPack pack = runtime::readPupPack(pupAssets(), folder);
    expect(pack.screens.path == folder + "Screens.pup", "screens.pup is found, case ignored");
    expect(pack.triggers.csv.rows().size() == 6, "the pack's triggers are read");
    expect(runtime::changedPupFiles(pack).empty(), "an unchanged pack changes no file");
    expect((runtime::pupPlaylistFolders(pack) == std::vector<std::string>{"intro", "gone"}),
           "the playlists' folders are listed");
    expect((runtime::pupPlaylistFiles(pack, "Intro") == std::vector<std::string>{"intro.mp4"}),
           "a playlist's files are its folder's own");
    expect((runtime::pupScreenNumbers(pack) == std::vector<std::string>{"2", "10"}),
           "the screens are listed");
    expect(pack.screens.csv.lines[1].fields[runtime::kScreenCustomPos] ==
               "2,17.188,10.741,65.521,65.556",
           "a screen's position stays one field");

    const std::vector<runtime::PackIssue> issues = runtime::checkPupPack(pack);
    expect(hasIssue(issues, "playlist gone has no folder", true), "a playlist without files");
    expect(hasIssue(issues, "plays none.mp4", true), "a trigger's missing file");
    expect(hasIssue(issues, "playlist nowhere", true), "a trigger's missing playlist");
    expect(hasIssue(issues, "fires on D500", false), "a trigger fired twice on a screen");
    expect(hasIssue(issues, "screen 7", false), "a trigger on a screen the pack lacks");
    expect(!hasIssue(issues, "The trigger 2 ", true), "names are compared without their case");
    expect(!hasIssue(issues, "The trigger 6 ", false) && !hasIssue(issues, "The trigger 6 ", true),
           "an inactive trigger is not checked");

    const std::size_t line = runtime::addPupTrigger(pack, "intro", "intro.mp4");
    const io::CsvLine& added = pack.triggers.csv.lines[line];
    expect(added.fields[runtime::kTriggerId] == "7" &&
               added.fields[runtime::kTriggerTrigger] == "D503" &&
               added.fields[runtime::kTriggerScreen] == "10",
           "a new trigger takes the next ID, the next D number and its playlist's screen");
    pack.triggers.csv.lines[0].set(runtime::kTriggerDescription, "Power on, again");
    const std::vector<model::Asset> changed = runtime::changedPupFiles(pack);
    expect(changed.size() == 1 && changed[0].path == folder + "triggers.pup",
           "only the changed file is written");
    const std::string triggers = text(changed[0]);
    expect(triggers.find("\n1,1,\"Power on, again\",\"D0\",10,") != std::string::npos,
           "the changed trigger keeps its quotes: " + triggers);
    expect(triggers.find("\n2,1,\"Attract\",\"D500\",10,\"Intro\",\"INTRO.mp4\",100,1,0,0,0,"
                         "\"Loop\",\"\"\n") != std::string::npos,
           "the others stay as they were");
    expect(triggers.find("\n7,1,\"\",\"D503\",10,\"intro\",\"intro.mp4\",,1,0,0,0,\"Normal\","
                         "\"\"\n") != std::string::npos,
           "the new trigger is written as the others are: " + triggers);
    expect(runtime::pupFieldText("say \"hi\"\n") == "say hi", "a field cannot hold quotes");

    runtime::PupPack fresh = runtime::newPupPack("pup/pupvideos/new/");
    const std::vector<model::Asset> files = runtime::changedPupFiles(fresh);
    expect(files.size() == 3, "a new pack writes its three files");
    expect(text(files[0]) ==
               "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\n"
               "2,Backglass,,,0,Show,100,\n",
           "a new pack has the Backglass screen: " + text(files[0]));
    expect(runtime::addPupScreen(fresh) == 1 &&
               fresh.screens.csv.lines[1].fields[runtime::kScreenNumber] == "3",
           "a new screen takes the next number");
    runtime::addPupPlaylist(fresh, "videos", "3");
    expect(hasIssue(runtime::checkPupPack(fresh), "playlist videos has no folder", true),
           "a playlist wants a folder with files");
}

std::vector<model::Asset> altSoundAssets()
{
    const std::string folder = "pinmame/altsound/test/";
    return {
        bytesAsset(folder + "altsound.csv",
                   "ID,CHANNEL,DUCK,GAIN,LOOP,STOP,NAME,FNAME,GROUP\n"
                   "0x0000,-1,100,100,0,0,\"control\",-,,\n"
                   "0x0001,0,100,100,100,0,\"music\",\"samples/0001.flac\",,\n"
                   "0x0002,-1,7,100,0,0,\"sfx\",\"samples/missing.flac\",1\n"
                   "0x10FF,-1,100,100,0,0,\"own\",\"samples/own.flac\"\n"
                   "zz,-1,100,100,0,0,\"bad\",\"samples/0001.flac\"\n"
                   "0x0003,5,x,100,0,0,\"odd\",\"samples\\0001.flac\"\n"),
        bytesAsset(folder + "altsound.ini", "[format]\nformat = altsound\n"),
        bytesAsset(folder + "samples/0001.flac", "flac"),
        bytesAsset(folder + "samples/own.flac", "flac"),
    };
}

void testAltSoundPack()
{
    const std::string folder = "pinmame/altsound/test/";
    runtime::AltSoundPack pack = runtime::readAltSoundPack(altSoundAssets(), folder);
    expect(pack.unsupported.empty(), "an altsound.csv pack is opened");
    expect(runtime::changedAltSoundFiles(pack).empty(), "an unchanged pack changes no file");
    expect(runtime::altSoundColumn(pack, "GROUP") == 8 &&
               runtime::altSoundColumn(pack, "DUCKS") == -1 &&
               runtime::altSoundColumn(pack, "FNAME") == 7,
           "the columns are found by place and by name");
    expect(runtime::nextAltSoundId(pack) == 0x1100, "the next own ID follows the highest");
    expect(runtime::altSoundId(0x1a) == "0x001A" && runtime::parseAltSoundId("0x001a") == 0x1a &&
               runtime::parseAltSoundId("1a") == 0x1a && !runtime::parseAltSoundId("x"),
           "IDs are written and read as hex");

    const std::vector<runtime::PackIssue> issues = runtime::checkAltSoundPack(pack);
    expect(hasIssue(issues, "plays samples/missing.flac", true), "a missing sample");
    expect(hasIssue(issues, "The ID zz", true), "an ID that is no hex number");
    expect(hasIssue(issues, "channel 5", false), "an unknown channel");
    expect(hasIssue(issues, "needs numbers", true), "a DUCK that is no number");
    expect(!hasIssue(issues, "samples/0001.flac", true),
           "a backslash in a path is a slash to AltSound");
    expect(!hasIssue(issues, "The sound 0x0000 plays", true), "a control row plays nothing");

    const int ducks = runtime::altSoundColumn(pack, "DUCKS", true);
    expect(ducks == 9, "a column the file lacks is added after the others");
    const std::size_t line = runtime::addAltSoundRow(pack, runtime::nextAltSoundId(pack),
                                                     "count, ten", "samples/own.flac");
    pack.csv.csv.lines[line].set(static_cast<std::size_t>(ducks), "music");
    const std::vector<model::Asset> changed = runtime::changedAltSoundFiles(pack);
    expect(changed.size() == 1, "the changed altsound.csv is written");
    const std::string csv = text(changed[0]);
    expect(csv.rfind("ID,CHANNEL,DUCK,GAIN,LOOP,STOP,NAME,FNAME,GROUP,DUCKS\n", 0) == 0,
           "the header has the new column: " + csv);
    expect(csv.find("\n0x0001,0,100,100,100,0,\"music\",\"samples/0001.flac\",,\n") !=
               std::string::npos,
           "the other rows stay as they were");
    expect(csv.find("\n0x1100,-1,100,100,0,0,\"count  ten\",\"samples/own.flac\",,music\n") !=
               std::string::npos,
           "the new row: quoted as its columns are, no comma in a field: " + csv);

    std::vector<model::Asset> gsound = {bytesAsset(folder + "g-sound.csv", "ID,TYPE\n")};
    expect(!runtime::readAltSoundPack(gsound, folder).unsupported.empty(),
           "a G-Sound pack is not opened");
    expect(runtime::changedAltSoundFiles(runtime::readAltSoundPack(gsound, folder)).empty(),
           "and nothing of it is written");
    const runtime::AltSoundPack fresh = runtime::newAltSoundPack(folder);
    expect(text(runtime::changedAltSoundFiles(fresh).at(0)) ==
               "ID,CHANNEL,DUCK,GAIN,LOOP,STOP,NAME,FNAME\n",
           "a new pack has the classic header");
}

// Trinity's own packs, the only copies: read from where they are, never written.
void testTrinityPacks()
{
    const std::filesystem::path table = std::filesystem::path(PPUC_CONFIG_STACK_DIR) /
                                        "PPUC_Game_Dirty_Harry" / "Dirty_Harry" / "tables" /
                                        "dirty-harry-trinity";
    const std::filesystem::path pup = table / "pupvideos" / "ppuc_trinity";
    const std::filesystem::path altsound = table / "pinmame" / "altsound" / "ppuc_trinity";
    if (!std::filesystem::exists(pup / "triggers.pup") ||
        !std::filesystem::exists(altsound / "altsound.csv")) {
        std::cout << "Trinity's packs are not checked out; their round trip is skipped\n";
        return;
    }
    auto assetsOf = [](const std::filesystem::path& root, const std::string& folder) {
        std::vector<model::Asset> assets;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
            if (entry.is_regular_file()) {
                model::Asset asset;
                asset.path = folder + entry.path().lexically_relative(root).generic_string();
                asset.sourceFile = entry.path();
                assets.push_back(std::move(asset));
            }
        }
        return assets;
    };
    const std::string pupFolder = "pup/pupvideos/ppuc_trinity/";
    runtime::PupPack pack = runtime::readPupPack(assetsOf(pup, pupFolder), pupFolder);
    expect(runtime::changedPupFiles(pack).empty(), "Trinity's PUP pack is written as it is");
    for (const runtime::PackIssue& issue : runtime::checkPupPack(pack)) {
        expect(!issue.error, "Trinity's PUP pack: " + text::render(issue.text));
    }
    const std::string before = *pack.triggers.original;
    const std::size_t first = pack.triggers.csv.rows().front();
    pack.triggers.csv.lines[first].set(runtime::kTriggerVolume, "90");
    const std::string after = text(runtime::changedPupFiles(pack).at(0));
    expect(after.size() == before.size() - 1, "one field changed changes one field");

    const std::string altFolder = "pinmame/altsound/ppuc_trinity/";
    runtime::AltSoundPack sounds =
        runtime::readAltSoundPack(assetsOf(altsound, altFolder), altFolder);
    expect(sounds.unsupported.empty() && runtime::changedAltSoundFiles(sounds).empty(),
           "Trinity's AltSound pack is written as it is");
    for (const runtime::PackIssue& issue : runtime::checkAltSoundPack(sounds)) {
        expect(!issue.error, "Trinity's AltSound pack: " + text::render(issue.text));
    }
    expect(runtime::altSoundColumn(sounds, "DUCK_HOLD") > 8, "PPUC's columns are found");
}

} // namespace

} // namespace ppucconfig::test

void runPackEditTests()
{
    using namespace ppucconfig::test;
    testCsvKeepsWhatItDoesNotChange();
    testCsvEncodings();
    testPupPack();
    testAltSoundPack();
    testTrinityPacks();
}
