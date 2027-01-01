// A PUP pack converted for a machine's screens (runtime/PupConvert): which screens the layout
// shows and how big, what happens to each file, ffmpeg's arguments and ffprobe's output, the
// converted folder and a second run into it. With an ffmpeg that has libx265 in PATH, a real
// video is converted as well.

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string_view>

#include "TestSupport.h"
#include "io/Csv.h"
#include "io/Process.h"
#include "io/Utf8Path.h"
#include "project/ProjectFile.h"
#include "project/VariantExport.h"
#include "runtime/PupConvert.h"
#include "runtime/PupOverlay.h"
#include "runtime/PupPackSource.h"
#include "io/Zip.h"

namespace ppucconfig::test {

namespace {

namespace fs = std::filesystem;
using runtime::PupFileAction;
using runtime::PupLayout;
using runtime::PupMonitor;

void write(const fs::path& path, const std::string& bytes)
{
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << bytes;
}

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

PupMonitor monitor(int width, int height)
{
    PupMonitor result;
    result.shown = true;
    result.width = width;
    result.height = height;
    return result;
}

// A pack as PPUC games and ROM packs have them: a backglass with a scene placed in it, a topper,
// a FullDMD, a screen that only plays music, a video nothing plays, a font.
void writePack(const fs::path& folder)
{
    write(folder / "screens.pup",
          "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\r\n"
          "0,Topper,top,,0,Show,100,\r\n"
          "2,Backglass,bg,,0,ForceBack,100,\r\n"
          "4,Music,,,0,MusicOnly,100,\r\n"
          "5,FullDMD,,,0,Show,100,\r\n"
          "10,Scene,,,0,ForcePop,100,\"2,10,20,50,50\"\r\n");
    write(folder / "playlists.pup",
          "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\r\n"
          "0,top,,0,0,100,1\r\n"
          "2,bg,,0,0,100,1\r\n"
          "10,scenes,,0,0,100,1\r\n"
          "4,music,,0,0,100,1\r\n"
          "5,dmd,,0,0,100,1\r\n");
    write(folder / "triggers.pup",
          "ID,Active,Descript,Trigger,ScreenNum,PlayList,PlayFile,Volume,Priority,Length,"
          "Counter,RestSeconds,Loop,Defaults\r\n"
          "1,1,,D1,10,Scenes,A.mp4,,1,0,0,0,Normal,\r\n"
          "2,1,,D2,10,bg,intro.mp4,,1,0,0,0,Normal,\r\n");
    write(folder / "top" / "top.mp4", "topper video");
    write(folder / "bg" / "intro.mp4", "backglass video");
    write(folder / "bg" / "still.png", "image");
    write(folder / "scenes" / "a.mp4", "scene video");
    write(folder / "music" / "song.mp3", "music");
    write(folder / "dmd" / "dmd.mp4", "dmd video");
    write(folder / "unused" / "old.mp4", "nobody plays it");
    write(folder / "fonts" / "font.ttf", "font");
}

// The name as a view: a const std::string& made from a literal is a temporary, and GCC 15's
// -Wdangling-reference takes the returned reference for one into it.
const runtime::PupFilePlan& planOf(const runtime::PupConversionPlan& plan, std::string_view file)
{
    for (const runtime::PupFilePlan& item : plan.files) {
        if (item.file == file) {
            return item;
        }
    }
    fail("no plan for " + std::string(file));
}

void testPlacesTheScreensTheLayoutShows()
{
    TemporaryFolder folder;
    writePack(folder.path());
    const runtime::PupPack pack = runtime::readPupPackFolder(folder.path());

    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    const std::vector<runtime::PupScreenPlacement> placements =
        runtime::placePupScreens(pack, layout);
    expect(placements.size() == 2, "the backglass and the scene placed in it");
    expect(placements[0].screen == "2" && placements[0].width == 1920 &&
               placements[0].height == 1080,
           "the backglass at the monitor's size");
    expect(placements[1].screen == "10" && placements[1].width == 960 &&
               placements[1].height == 540,
           "the scene at half of the backglass: 960x540");
    expect(placements[1].x == 192 && placements[1].y == 216,
           "the scene placed 10% and 20% into the backglass: 192,216");

    layout.scoreView = monitor(1280, 390);
    layout.topper = monitor(1281, 333);
    const std::vector<runtime::PupScreenPlacement> all = runtime::placePupScreens(pack, layout);
    expect(all.size() == 4, "the topper and the FullDMD as well");
    const auto topper = std::find_if(all.begin(), all.end(), [](const auto& placement) {
        return placement.screen == "0";
    });
    expect(topper != all.end() && topper->width == 1280 && topper->height == 332,
           "sizes are even: 1281x333 becomes 1280x332");
}

void testBackglassFallsBackToScreenSix()
{
    TemporaryFolder folder;
    write(folder.path() / "screens.pup",
          "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\n"
          "2,Backglass,,,0,Off,100,\n"
          "6,Backglass 4x3,bg,,0,Show,100,\n");
    write(folder.path() / "playlists.pup",
          "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\n6,bg,,0,0,100,1\n");
    write(folder.path() / "bg" / "a.mp4", "video");
    PupLayout layout;
    layout.backglass = monitor(1024, 768);
    const runtime::PupConversionPlan plan =
        runtime::planPupConversion(runtime::readPupPackFolder(folder.path()), layout);
    expect(plan.placements.size() == 1 && plan.placements[0].screen == "6",
           "screen 2 is off, so the backglass shows screen 6, as PUP does");
    expect(planOf(plan, "bg/a.mp4").action == PupFileAction::Convert, "its video is converted");
    expect(plan.screensOff.empty(), "an Off screen stays as it is, nothing else is switched off");
}

void testPlansEveryFile()
{
    TemporaryFolder folder;
    writePack(folder.path());
    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    const runtime::PupConversionPlan plan =
        runtime::planPupConversion(runtime::readPupPackFolder(folder.path()), layout);

    const runtime::PupFilePlan& intro = planOf(plan, "bg/intro.mp4");
    expect(intro.action == PupFileAction::Convert && intro.width == 1920 && intro.height == 1080,
           "a video on the backglass and on the scene is encoded for the larger, 1920x1080");
    expect(intro.screens == std::vector<std::string>({"10", "2"}), "both screens play it");
    const runtime::PupFilePlan& scene = planOf(plan, "scenes/a.mp4");
    expect(scene.action == PupFileAction::Convert && scene.width == 960 && scene.height == 540,
           "the trigger names A.mp4, the case is ignored: 960x540");
    expect(planOf(plan, "top/top.mp4").action == PupFileAction::LeaveOut,
           "the topper is not shown: its video is left out");
    expect(planOf(plan, "dmd/dmd.mp4").action == PupFileAction::LeaveOut,
           "neither is the FullDMD's");
    expect(planOf(plan, "music/song.mp3").action == PupFileAction::Copy,
           "a screen that only plays music keeps its music");
    expect(planOf(plan, "bg/still.png").action == PupFileAction::Copy, "a shown image is copied");
    expect(planOf(plan, "unused/old.mp4").action == PupFileAction::LeaveOut,
           "a video nothing plays is left out");
    expect(planOf(plan, "fonts/font.ttf").action == PupFileAction::Copy, "a font is kept");
    expect(planOf(plan, "triggers.pup").action == PupFileAction::Copy, "the .pup files are kept");

    expect(plan.screensOff == std::vector<std::string>({"0", "5"}),
           "the topper and the FullDMD are switched off");
    const std::string screens = io::writeCsv(plan.screens.csv);
    expect(screens.find("0,Topper,top,,0,Off,100,\r\n") != std::string::npos,
           "the topper's mode is Off");
    expect(screens.find("4,Music,,,0,MusicOnly,100,\r\n") != std::string::npos,
           "the music screen is as it was");
    expect(screens.find("10,Scene,,,0,ForcePop,100,\"2,10,20,50,50\"\r\n") != std::string::npos,
           "a shown screen's line is kept byte for byte");
}

// The Ghostbusters pack: playlists.pup names screen 0, the topper, for every folder. PUP does not
// look at it, so a video has the size of the screens the triggers play it on.
void testIgnoresThePlaylistsScreenOfAPlayedFile()
{
    TemporaryFolder folder;
    write(folder.path() / "screens.pup",
          "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\n"
          "2,Backglass,,,,ForceBack,,\n"
          "16,screen1,screen1,loop.mp4,,ForceBack,1,\"2,1.042,78.241,14.792,14.815\"\n"
          "0,Topper,toppermain,main.mp4,,ForceBack,1,\"2,32.083,75.556,35.833,20.185\"\n");
    write(folder.path() / "playlists.pup",
          "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\n"
          "0,screen1,,0,30,100,0\n0,toppermain,,0,30,100,0\n0,spare,,0,30,100,0\n");
    write(folder.path() / "triggers.pup",
          "ID,Active,Descript,Trigger,ScreenNum,PlayList,PlayFile,Volume,Priority,Length,"
          "Counter,RestSeconds,Loop,Defaults\n"
          "1,1,,D1,16,screen1,scene.mp4,,1,0,0,0,Normal,\n");
    write(folder.path() / "screen1" / "loop.mp4", "video");
    write(folder.path() / "screen1" / "scene.mp4", "video");
    write(folder.path() / "screen1" / "unused.mp4", "video");
    write(folder.path() / "toppermain" / "main.mp4", "video");
    write(folder.path() / "spare" / "spare.mp4", "video");
    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    const runtime::PupConversionPlan plan =
        runtime::planPupConversion(runtime::readPupPackFolder(folder.path()), layout);
    for (const char* file : {"screen1/loop.mp4", "screen1/scene.mp4", "screen1/unused.mp4"}) {
        const runtime::PupFilePlan& item = planOf(plan, file);
        expect(item.screens == std::vector<std::string>({"16"}) && item.width == 284 &&
                   item.height == 160,
               "the small screen's video has the small screen's size, not the topper's");
    }
    const runtime::PupFilePlan& topper = planOf(plan, "toppermain/main.mp4");
    expect(topper.width == 688 && topper.height == 218, "the topper's video has the topper's");
    expect(planOf(plan, "spare/spare.mp4").screens == std::vector<std::string>({"0"}),
           "a playlist nothing plays from keeps its own screen");
}

void testReadsFfprobe()
{
    const runtime::PupMediaInfo h264 = runtime::parsePupProbe(
        "codec_name=h264|profile=High|codec_type=video|width=1258|height=708|pix_fmt=yuv420p|"
        "r_frame_rate=25/1|avg_frame_rate=25/1|disposition:attached_pic=0\n"
        "codec_name=aac|profile=LC|codec_type=audio|r_frame_rate=0/0|avg_frame_rate=0/0|"
        "disposition:attached_pic=0\n");
    expect(h264.video && h264.codec == "h264" && h264.width == 1258 && h264.height == 708 &&
               h264.frameRate == 25 && h264.audio && !h264.alpha,
           "an H.264 video with sound");

    const runtime::PupMediaInfo webm = runtime::parsePupProbe(
        "codec_name=vp9|profile=Profile 0|codec_type=video|width=640|height=360|"
        "pix_fmt=yuv420p|r_frame_rate=30/1|avg_frame_rate=30/1|disposition:attached_pic=0|"
        "tag:alpha_mode=1\n");
    expect(webm.alpha, "WebM keeps its alpha beside the picture: the tag says so");

    const runtime::PupMediaInfo cover = runtime::parsePupProbe(
        "codec_name=mjpeg|codec_type=video|width=300|height=300|pix_fmt=yuvj420p|"
        "r_frame_rate=90000/1|avg_frame_rate=0/0|disposition:attached_pic=1\n"
        "codec_name=hevc|profile=Main|codec_type=video|width=1920|height=1080|"
        "pix_fmt=yuv420p|r_frame_rate=30000/1001|avg_frame_rate=30000/1001|"
        "disposition:attached_pic=0\n");
    expect(cover.codec == "hevc" && cover.width == 1920, "a cover image is no video stream");
    expect(runtime::pupVideoConforms(cover, 1920, 1080),
           "HEVC Main at that size and 29.97 frames a second is copied as it is");
    expect(!runtime::pupVideoConforms(cover, 1280, 720), "at another size it is not");
    expect(!runtime::pupVideoConforms(h264, 1258, 708), "H.264 is converted");
}

void testEncodesForThePis()
{
    runtime::PupMediaInfo source;
    source.video = true;
    source.frameRate = 60;
    source.audio = true;
    const std::vector<std::string> arguments =
        runtime::pupEncodeArguments("in put.mov", "out.mp4", 1920, 1080, source);
    const auto has = [&](const std::string& value) {
        return std::find(arguments.begin(), arguments.end(), value) != arguments.end();
    };
    const auto after = [&](const std::string& option) -> std::string {
        const auto found = std::find(arguments.begin(), arguments.end(), option);
        return found == arguments.end() || found + 1 == arguments.end() ? "" : *(found + 1);
    };
    expect(after("-i") == "in put.mov" && arguments.back() == "out.mp4",
           "the paths are arguments of their own, blanks and all");
    expect(after("-c:v") == "libx265" && after("-profile:v") == "main", "HEVC Main");
    expect(after("-vf").find("scale=1920:1080") == 0 &&
               after("-vf").find(",fps=30,format=yuv420p") != std::string::npos,
           "scaled to the screen, 60 frames a second capped at 30, 4:2:0");
    expect(after("-x265-params").find("keyint=30:min-keyint=30:scenecut=0:open-gop=0") == 0 &&
               after("-x265-params").find("level-idc=4.1") != std::string::npos,
           "a keyframe every second, closed GOPs, level 4.1");
    expect(after("-ar") == "48000" && after("-c:a") == "aac", "AAC at the mixer's 48 kHz");
    expect(has("+faststart") && after("-f") == "mp4", "MP4 with the index first");

    source.frameRate = 25;
    source.audio = false;
    const std::vector<std::string> quiet =
        runtime::pupEncodeArguments("a.mp4", "b.mp4", 3840, 2160, source);
    const auto quietAfter = [&](const std::string& option) -> std::string {
        const auto found = std::find(quiet.begin(), quiet.end(), option);
        return found == quiet.end() || found + 1 == quiet.end() ? "" : *(found + 1);
    };
    expect(quietAfter("-vf").find("fps=") == std::string::npos, "25 frames a second are kept");
    expect(quietAfter("-x265-params").find("keyint=25") == 0 &&
               quietAfter("-x265-params").find("level-idc=5.1") != std::string::npos,
           "a keyframe every 25 frames; 4K needs level 5.1");
    expect(std::find(quiet.begin(), quiet.end(), "-an") != quiet.end(), "no sound, no track");
}

// H.264 for a Pi 3 or Zero 2 W: the profile, and no video larger than its decoder takes.
void testEncodesForThePi3()
{
    using runtime::PupCodec;
    runtime::PupMediaInfo source;
    source.video = true;
    source.frameRate = 60;
    const std::vector<std::string> arguments = runtime::pupEncodeArguments(
        "in.mov", "out.mp4", 1920, 1080, source, runtime::PupFit::Stretch, PupCodec::H264);
    const auto after = [&](const std::string& option) -> std::string {
        const auto found = std::find(arguments.begin(), arguments.end(), option);
        return found == arguments.end() || found + 1 == arguments.end() ? "" : *(found + 1);
    };
    expect(after("-c:v") == "libx264" && after("-profile:v") == "high" &&
               after("-level:v") == "4.1" && after("-maxrate") == "8M",
           "H.264 High, level 4.1, the bit rate capped");
    expect(after("-x264-params").find("keyint=30:min-keyint=30:scenecut=0:open-gop=0:ref=2") == 0,
           "a keyframe every second, two reference frames");
    expect(after("-x265-params").empty() && after("-tag:v").empty(), "nothing of HEVC's");

    const auto size = [](int width, int height, PupCodec codec) {
        const runtime::PupVideoSize fitted = runtime::pupEncodeSize(width, height, codec);
        return std::to_string(fitted.width) + "x" + std::to_string(fitted.height);
    };
    expect(size(1920, 1080, PupCodec::H264) == "1920x1080", "1080p stays");
    expect(size(1080, 1920, PupCodec::H264) == "1080x1920", "also on its side");
    expect(size(3840, 2160, PupCodec::H264) == "1920x1080", "4K becomes 1080p");
    expect(size(2560, 720, PupCodec::H264) == "1920x540", "a wide one keeps its shape");
    expect(size(3840, 2160, PupCodec::Hevc) == "3840x2160", "HEVC is encoded as shown");
    const runtime::PupVideoSize square = runtime::pupEncodeSize(1920, 1920, PupCodec::H264);
    expect(square.width == square.height && square.width % 2 == 0 && square.width > 1400 &&
               ((square.width + 15) / 16) * ((square.height + 15) / 16) <= 8160,
           "a square one has no more macroblocks than 1080p");

    runtime::PupMediaInfo h264 = runtime::parsePupProbe(
        "codec_name=h264|profile=High|codec_type=video|width=1280|height=720|pix_fmt=yuv420p|"
        "level=41|r_frame_rate=30/1|avg_frame_rate=30/1|disposition:attached_pic=0\n");
    expect(h264.level == 41 && runtime::pupVideoConforms(h264, 1280, 720, PupCodec::H264) &&
               !runtime::pupVideoConforms(h264, 1280, 720),
           "H.264 High is copied for a Pi 3 and converted for a Pi 5");
    h264.level = 51;
    expect(!runtime::pupVideoConforms(h264, 1280, 720, PupCodec::H264),
           "level 5.1 is more than the decoder takes");
    h264.level = 41;
    h264.profile = "High 10";
    expect(!runtime::pupVideoConforms(h264, 1280, 720, PupCodec::H264), "so is 10 bit");
}

void testLayoutText()
{
    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    layout.topper = monitor(1280, 390);
    const std::optional<PupLayout> read =
        runtime::parsePupScreensIni(runtime::writePupScreensIni(layout));
    expect(read && read->backglass.shown && read->backglass.width == 1920 &&
               read->backglass.height == 1080 && !read->scoreView.shown && read->topper.shown &&
               read->topper.height == 390,
           "ppuc-screens.ini reads back as written");
    expect(read->codec == runtime::PupCodec::Hevc, "HEVC, unless the machine says otherwise");
    layout.codec = runtime::PupCodec::H264;
    const std::optional<PupLayout> small =
        runtime::parsePupScreensIni(runtime::writePupScreensIni(layout));
    expect(small && small->codec == runtime::PupCodec::H264 && small->backglass.width == 1920,
           "and so does the codec");
    expect(runtime::parsePupScreensIni("[Backglass]\nShown=1\n")->codec ==
               runtime::PupCodec::Hevc,
           "a pack converted before the codec was written is HEVC");
    expect(!runtime::parsePupScreensIni("nothing"), "a file without windows is none");
    expect(runtime::parsePupMonitor("OFF") && !runtime::parsePupMonitor("off")->shown, "off");
    const std::optional<PupMonitor> size = runtime::parsePupMonitor(" 1280x720 ");
    expect(size && size->shown && size->width == 1280 && size->height == 720, "WxH");
    expect(!runtime::parsePupMonitor("1280") && !runtime::parsePupMonitor("4x3"),
           "anything else is not a monitor");
}

// ffprobe and ffmpeg stand-ins: a file's bytes say what it is, an encode writes the arguments.
runtime::PupMediaTools fakeTools(std::vector<std::string>* encoded)
{
    runtime::PupMediaTools tools;
    tools.probe = [](const fs::path& file) -> std::optional<runtime::PupMediaInfo> {
        const std::string bytes = read(file);
        runtime::PupMediaInfo info;
        info.video = true;
        info.codec = "h264";
        info.pixelFormat = "yuv420p";
        info.width = 1280;
        info.height = 720;
        info.frameRate = 30;
        info.alpha = bytes.find("alpha") != std::string::npos;
        return info;
    };
    tools.encode = [encoded](const std::vector<std::string>& arguments, std::string* error) {
        const std::string output = arguments.back();
        if (output.find("broken") != std::string::npos) {
            *error = "Invalid data found when processing input";
            return false;
        }
        write(io::pathFromUtf8(output), "encoded " + arguments[6]);
        encoded->push_back(output);
        return true;
    };
    return tools;
}

void testConvertsIntoAFolder()
{
    TemporaryFolder folder;
    const fs::path source = folder.path() / "pack";
    const fs::path target = folder.path() / "converted";
    writePack(source);
    write(source / "scenes" / "glass.webm", "alpha video");
    write(source / "scenes" / "broken.mp4", "not a video");

    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    layout.topper = monitor(1280, 390);
    std::vector<std::string> encoded;
    std::vector<std::string> seen;
    std::map<std::string, runtime::PupConvertProgress> outcomes;
    const runtime::PupConvertReport first = runtime::convertPupPack(
        source, target, layout, fakeTools(&encoded),
        [&](const runtime::PupConvertProgress& progress) {
            if (progress.file.empty()) {
                expect(progress.done == progress.total, "the last step says all is done");
            } else if (progress.state == runtime::PupFileState::Running) {
                seen.push_back(progress.file);
            } else {
                outcomes[progress.file] = progress;
            }
        });
    const runtime::PupConvertProgress& intro = outcomes["bg/intro.mp4"];
    expect(intro.state == runtime::PupFileState::Converted && intro.source &&
               runtime::describePupVideo(*intro.source) == "H.264 1280x720" &&
               intro.sourceBytes == 15 && intro.resultBytes > 0,
           "a converted video's outcome says what the source was, and both sizes");
    expect(outcomes["scenes/broken.mp4"].state == runtime::PupFileState::Failed &&
               outcomes["scenes/broken.mp4"].message.find("Invalid data") != std::string::npos,
           "a failed one says why");
    expect(outcomes["bg/still.png"].state == runtime::PupFileState::Copied,
           "a copied file is done as well");
    expect(first.converted == 3, "the backglass, the scene and the topper video are encoded");
    expect(first.alpha == std::vector<std::string>({"scenes/glass.webm"}),
           "a video with alpha is listed");
    expect(read(target / "scenes" / "glass.webm") == "alpha video", "and copied as it is");
    expect(first.failed.size() == 1 && first.failed[0].first == "scenes/broken.mp4" &&
               first.failed[0].second.find("Invalid data") != std::string::npos,
           "a failed encode is reported with ffmpeg's message");
    expect(!fs::exists(target / "scenes" / "broken.mp4.ppuc-part") &&
               !fs::exists(target / "scenes" / "broken.mp4"),
           "and leaves nothing behind");
    expect(read(target / "bg" / "intro.mp4").find("encoded") == 0, "the video is the encoded one");
    expect(!fs::exists(target / "dmd" / "dmd.mp4") && !fs::exists(target / "unused"),
           "left out is not there");
    expect(read(target / "screens.pup").find("5,FullDMD,,,0,Off,100,") != std::string::npos,
           "screens.pup has the FullDMD off");
    const std::optional<PupLayout> written =
        runtime::parsePupScreensIni(read(target / runtime::kPupScreensIni));
    expect(written && written->topper.shown && written->topper.width == 1280,
           "ppuc-screens.ini says how it was converted");
    expect(!seen.empty() && seen.back() == "triggers.pup", "progress names each file");

    encoded.clear();
    const runtime::PupConvertReport again =
        runtime::convertPupPack(source, target, layout, fakeTools(&encoded));
    expect(encoded.empty() && again.converted == 0 && again.unchanged >= 3,
           "a second run converts nothing that did not change");

    layout.codec = runtime::PupCodec::H264;
    encoded.clear();
    const runtime::PupConvertReport other =
        runtime::convertPupPack(source, target, layout, fakeTools(&encoded));
    expect(other.converted == 3, "for another Pi every video is converted again");

    layout.topper = PupMonitor{};
    const runtime::PupConvertReport smaller =
        runtime::convertPupPack(source, target, layout, fakeTools(&encoded));
    expect(!fs::exists(target / "top" / "top.mp4"),
           "a window switched off takes its converted videos with it");
    expect(fs::exists(target / "bg" / "intro.mp4") && smaller.converted == 0,
           "the rest stays");

    const runtime::PupConvertReport inside =
        runtime::convertPupPack(source, source / "out", layout, fakeTools(&encoded));
    expect(!inside.notes.empty() && !fs::exists(source / "out"),
           "the pack is never converted into itself");
}

// With a real ffmpeg (libx265, libx264) in PATH: a test picture converted and probed.
void testRealFfmpeg(ppucconfig::runtime::PupCodec codec)
{
    text::Message error;
    const runtime::PupMediaTools tools = runtime::ffmpegPupTools({}, {}, &error, codec);
    if (!tools.encode) {
        std::cout << "  (no ffmpeg with the encoder in PATH: " << text::render(error)
                  << " - real conversion skipped)\n";
        return;
    }
    TemporaryFolder folder;
    const fs::path source = folder.path() / "pack with blanks";
    fs::create_directories(source / "bg");
    const io::ProcessResult made = io::runProcess(
        io::findProgram("ffmpeg"),
        {"-hide_banner", "-loglevel", "error", "-nostdin", "-y", "-f", "lavfi", "-i",
         "testsrc=size=320x240:rate=60:duration=1", "-f", "lavfi", "-i",
         "sine=frequency=440:duration=1", "-c:v", "libx264", "-c:a", "aac", "-shortest",
         io::utf8FromPath(source / "bg" / "intro clip.mp4")});
    expect(made.succeeded(), "ffmpeg makes a test video: " + made.output);
    write(source / "screens.pup",
          "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\n"
          "2,Backglass,bg,,0,Show,100,\n");
    write(source / "playlists.pup",
          "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\n2,bg,,0,0,100,1\n");

    PupLayout layout;
    layout.codec = codec;
    layout.backglass = monitor(256, 144);
    const fs::path target = folder.path() / "converted";
    const runtime::PupConvertReport report = runtime::convertPupPack(source, target, layout, tools);
    expect(report.converted == 1 && report.failed.empty(),
           "the clip is converted: " +
               (report.failed.empty() ? std::string() : report.failed[0].second));
    const std::optional<runtime::PupMediaInfo> info =
        tools.probe(target / "bg" / "intro clip.mp4");
    expect(info && info->codec == runtime::pupCodecName(codec) &&
               runtime::pupVideoConforms(*info, 256, 144, codec) && info->audio,
           "HEVC Main or H.264 High at 256x144, 30 frames a second, with its sound");
}

// The machine's monitors name the PUP windows; a window on a monitor without a size is off.
void testMachineLayout()
{
    model::Game game;
    expect(!runtime::machinePupLayout(game), "no monitors, no PUP windows");
    value::Value monitors = value::Value::list();
    auto monitor = [](int screen, const char* pup, int width, int height) {
        value::Value item = value::Value::map();
        item.set("screen", value::Value::integer(screen));
        item.set("name", value::Value::string("Monitor"));
        if (pup) {
            item.set("pup", value::Value::string(pup));
        }
        if (width > 0) {
            item.set("width", value::Value::integer(width));
            item.set("height", value::Value::integer(height));
        }
        return item;
    };
    monitors.push(monitor(0, "Backglass", 1920, 1080));
    monitors.push(monitor(1, nullptr, 1920, 480));
    game.game().fields.set("monitors", monitors);
    std::optional<PupLayout> layout = runtime::machinePupLayout(game);
    expect(layout && layout->backglass.shown && layout->backglass.width == 1920 &&
               !layout->scoreView.shown && !layout->topper.shown,
           "the backglass on the first monitor, nothing else");

    monitors.push(monitor(2, "topper", 0, 0));
    game.game().fields.set("monitors", monitors);
    layout = runtime::machinePupLayout(game);
    expect(layout && !layout->topper.shown, "a topper on a monitor without a size is not shown");
    expect(layout->codec == runtime::PupCodec::Hevc, "without a Pi named, HEVC");
    game.game().fields.set("pupCodec", value::Value::string("h264"));
    expect(runtime::machinePupLayout(game)->codec == runtime::PupCodec::H264,
           "a Pi 3 or Zero 2 W gets H.264");
}

// The stick export leaves a game's PUP pack for converting, and the pack is converted from the
// project's files and from memory.
void testExportLeavesPacksForConverting()
{
    TemporaryFolder folder;
    writePack(folder.path() / "source");
    model::Game game;
    for (const auto& entry : fs::recursive_directory_iterator(folder.path() / "source")) {
        if (entry.is_regular_file()) {
            model::Asset asset;
            asset.path = "pup/pupvideos/pack/" +
                         io::utf8FromPath(fs::relative(entry.path(), folder.path() / "source"));
            asset.sourceFile = entry.path();
            game.assets().push_back(asset);
        }
    }
    model::Asset inMemory;
    inMemory.path = "pup/pupvideos/pack/bg/memory.mp4";
    inMemory.bytes = std::make_shared<const std::string>("video in memory");
    game.assets().push_back(inMemory);

    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    const fs::path target = folder.path() / "stick";
    const project::ExportResult exported =
        project::exportForDistribution(game, target, nullptr, &layout);
    expect(exported.ok, "exported: " + exported.error);
    expect(exported.pupPacks.size() == 1 && exported.pupPacks[0].folder == "pup/pupvideos/pack/" &&
               exported.pupPacks[0].target == target / "pup" / "pupvideos" / "pack",
           "the pack is left for converting");
    expect(!fs::exists(target / "pup" / "pupvideos" / "pack" / "bg" / "intro.mp4"),
           "and not copied as it is");

    std::vector<std::string> encoded;
    const project::PupPackExport& pack = exported.pupPacks[0];
    const runtime::PupConvertReport report = runtime::convertPupPackAssets(
        pack.assets, pack.folder, pack.target, layout, fakeTools(&encoded));
    expect(report.converted == 3 && report.failed.empty(),
           "intro, the scene and the video from memory are converted");
    expect(!fs::exists(pack.target / "bg" / "memory.mp4.ppuc-source"),
           "the video from memory was unpacked for ffmpeg and removed again");
    expect(read(pack.target / "fonts" / "font.ttf") == "font", "a font is copied");

    const runtime::PupConvertReport raw = runtime::convertPupPackAssets(
        pack.assets, pack.folder, folder.path() / "raw", layout, runtime::PupMediaTools{});
    expect(!raw.notes.empty() && raw.converted == 0 && raw.copied > 0 &&
               read(folder.path() / "raw" / "bg" / "intro.mp4") == "backglass video",
           "without ffmpeg the videos are copied as they are, with a note");
    expect(!fs::exists(folder.path() / "raw" / "top" / "top.mp4"),
           "what the machine does not show is still left out");

    const project::ExportResult plain = project::exportForDistribution(game, folder.path() / "plain");
    expect(plain.pupPacks.empty() &&
               fs::exists(folder.path() / "plain" / "pup" / "pupvideos" / "pack" / "top" /
                          "top.mp4"),
           "without PUP windows the pack is copied whole, as before");
}

} // namespace

// A pack as it is downloaded (after the Ghostbusters pack "GB1080p"): a folder with only the
// .pup files and PuPCapture for PinUP's DMD matching, the pack with the media but without
// PuPCapture, layout options with a batch file each, a readme.
void writeDownload(const fs::path& zipFile)
{
    io::ZipWriter zip(zipFile);
    const std::string screens = "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,"
                                "CustomPos\r\n"
                                "2,Backglass,bg,,0,ForceBack,100,\r\n"
                                "0,Topper,top,,0,Show,100,\r\n";
    const std::string inBackglass = "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,"
                                    "Priority,CustomPos\r\n"
                                    "2,Backglass,bg,,0,ForceBack,100,\r\n"
                                    "0,Topper,top,,0,Show,100,\"2,0,75,100,25\"\r\n";
    const std::string noTopper = "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,"
                                 "CustomPos\r\n"
                                 "2,Backglass,bg,,0,ForceBack,100,\r\n"
                                 "0,Topper,top,,0,Off,100,\r\n";
    const std::string playlists = "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\r\n"
                                  "2,bg,,0,0,100,1\r\n"
                                  "0,top,,0,0,100,1\r\n"
                                  "0,PuPCapture,,0,30,100,0\r\n";
    const std::string triggers = "ID,Active,Descript,Trigger,ScreenNum,PlayList,PlayFile,Volume,"
                                 "Priority,Length,Counter,RestSeconds,Loop,Defaults\r\n"
                                 "1,1,,D1,2,bg,a.mp4,,1,0,0,0,Normal,\r\n";
    bool ok = zip.add("GB/rom_1/screens.pup", screens) &&
              zip.add("GB/rom_1/playlists.pup", playlists) &&
              zip.add("GB/rom_1/triggers.pup", triggers) &&
              zip.add("GB/rom_1/PuPCapture/1.bmp", "capture") &&
              zip.add("GB/readme.txt", "Copy rom_1 to PinupSystem.") &&
              zip.add("GB/rom_1b2s/screens.pup", screens) &&
              zip.add("GB/rom_1b2s/playlists.pup", playlists) &&
              zip.add("GB/rom_1b2s/triggers.pup", triggers) &&
              zip.add("GB/rom_1b2s/bg/a.mp4", "backglass") &&
              zip.add("GB/rom_1b2s/top/t.mp4", "topper") &&
              zip.add("GB/rom_1b2s/Option 1 - No Topper.bat",
                      "@echo off\r\nREM the layout without topper\r\n"
                      "xcopy /y \"PuP-Pack_Options\\Option 1 - No Topper\\*.pup\"\r\npause\r\n") &&
              zip.add("GB/rom_1b2s/Option 2 - Topper on BG.bat",
                      "copy \"PuP-Pack_Options\\Option 2 - Topper on BG\\screens.pup\" .\r\n"
                      "del /q bg\\*.mp4\r\n") &&
              zip.add("GB/rom_1b2s/PuP-Pack_Options/Option 1 - No Topper/screens.pup", noTopper) &&
              zip.add("GB/rom_1b2s/PuP-Pack_Options/Option 1 - No Topper/playlists.pup",
                      playlists) &&
              zip.add("GB/rom_1b2s/PuP-Pack_Options/Option 1 - No Topper/triggers.pup",
                      triggers) &&
              zip.add("GB/rom_1b2s/PuP-Pack_Options/Option 2 - Topper on BG/screens.pup",
                      inBackglass) &&
              zip.add("__MACOSX/GB/._readme.txt", "fork") && zip.finish();
    expect(ok, "the download is written");
}

void testReadsADownloadedPack()
{
    TemporaryFolder folder;
    const fs::path zipFile = folder.path() / "GB.zip";
    writeDownload(zipFile);
    const runtime::PupPackSource source = runtime::readPupPackSource(zipFile);
    expect(source.usable() && source.zip, "the download is read");
    expect(source.packs.size() == 2, "two pack folders");
    expect(source.usable() &&
               source.packs[static_cast<std::size_t>(source.chosen)].folder == "GB/rom_1b2s/",
           "the pack with the media is chosen");
    expect(source.captureFrom == "GB/rom_1/", "PuPCapture comes from the sibling");
    expect(source.suggestedName == "rom_1", "the name drops the b2s ending");
    expect(source.readme == "Copy rom_1 to PinupSystem.", "the readme is read");
    expect(source.options.size() == 2, "two options");
    if (source.options.size() != 2) {
        return;
    }
    const runtime::PupPackOption& noTopper = source.options[0];
    const runtime::PupPackOption& onBackglass = source.options[1];
    expect(noTopper.name == "Option 1 - No Topper" &&
               noTopper.script == "Option 1 - No Topper.bat",
           "an option is named after its folder and knows its batch file");
    expect(noTopper.copies.size() == 3 && noTopper.unknownLines.empty(),
           "xcopy of *.pup copies the three files; echo, rem and pause are no concern");
    expect(onBackglass.copies.size() == 1 && onBackglass.unknownLines.size() == 1 &&
               onBackglass.unknownLines[0] == "del /q bg\\*.mp4",
           "a plain copy is understood; anything else is listed, not run");
    expect(noTopper.windows == std::vector<runtime::PupWindow>{runtime::PupWindow::Backglass},
           "without the topper the option needs the backglass only");
    expect(onBackglass.windows ==
               std::vector<runtime::PupWindow>{runtime::PupWindow::Backglass},
           "the topper inside the backglass needs no topper monitor");

    const std::vector<model::Asset> assets = runtime::pupPackAssets(source, &noTopper, "rom_1");
    std::map<std::string, std::string> files;
    for (const model::Asset& asset : assets) {
        files[asset.path] = project::readAsset(asset).value_or("");
    }
    expect(files.count("rom_1/PuPCapture/1.bmp") == 1, "PuPCapture is added");
    expect(files.count("rom_1/bg/a.mp4") == 1 && files.count("rom_1/top/t.mp4") == 1,
           "the media are the pack's");
    expect(files["rom_1/screens.pup"].find("0,Topper,top,,0,Off") != std::string::npos,
           "the option's screens.pup replaces the pack's");
    expect(std::none_of(files.begin(), files.end(),
                        [](const auto& file) {
                            return file.first.find(".bat") != std::string::npos ||
                                   file.first.find("PuP-Pack_Options") != std::string::npos ||
                                   file.first.find("readme") != std::string::npos;
                        }),
           "batch files, options and the readme are no part of the pack");

    // Converted for a backglass only: the topper's video stays out, PuPCapture stays in although
    // the pack lists it as the topper's playlist.
    const runtime::PupPack pack = runtime::readPupPack(assets, "rom_1/");
    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    const runtime::PupConversionPlan plan = runtime::planPupConversion(pack, layout);
    std::map<std::string, PupFileAction> actions;
    for (const runtime::PupFilePlan& item : plan.files) {
        actions[item.file] = item.action;
    }
    expect(actions["PuPCapture/1.bmp"] == PupFileAction::Copy,
           "the DMD images of the triggers are kept, whatever screen lists them");
    expect(actions["top/t.mp4"] == PupFileAction::LeaveOut, "the topper video is left out");
    expect(actions["bg/a.mp4"] == PupFileAction::Convert, "the backglass video is converted");

    // The same download unpacked into a folder reads the same.
    const fs::path unpacked = folder.path() / "unpacked";
    io::ZipReader reader(zipFile);
    for (const std::string& name : reader.entryNames()) {
        const fs::path file = unpacked / io::pathFromUtf8(name);
        fs::create_directories(file.parent_path());
        expect(reader.extractTo(name, file), "unpacked");
    }
    const runtime::PupPackSource fromFolder = runtime::readPupPackSource(unpacked);
    expect(fromFolder.usable() && !fromFolder.zip && fromFolder.options.size() == 2 &&
               fromFolder.captureFrom == "GB/rom_1/",
           "an unpacked download reads as the zip");

    TemporaryFolder empty;
    expect(!runtime::readPupPackSource(empty.path()).usable(),
           "a folder without screens.pup is no pack");
}

// A PNG's header of that size, enough for what the core reads; colour type 6 has an alpha channel.
std::string pngHeader(int width, int height, char colour)
{
    std::string bytes("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16);
    for (const int number : {width, height}) {
        for (int shift = 24; shift >= 0; shift -= 8) {
            bytes += static_cast<char>((number >> shift) & 0xff);
        }
    }
    bytes += std::string("\x08", 1) + colour + std::string(3, '\0');
    bytes += std::string(4, '\0') + std::string(4, '\0') + "IDAT" + std::string(8, '\0');
    return bytes;
}

// The overlays of a pack: one chosen by its D0 trigger, others beside it, one of the user's own.
void testOverlays()
{
    const auto info = runtime::readPupOverlayInfo(pngHeader(1920, 1080, 6));
    expect(info && info->width == 1920 && info->height == 1080 && info->transparency,
           "a PNG's size and transparency");
    expect(!runtime::readPupOverlayInfo(pngHeader(1920, 1080, 2))->transparency,
           "a PNG without transparency");
    expect(!runtime::readPupOverlayInfo("GIF89a") && !runtime::readPupOverlayInfo(""), "no PNG");

    TemporaryFolder folder;
    const std::string triggerHeader =
        "ID,Active,Descript,Trigger,ScreenNum,PlayList,PlayFile,Volume,Priority,Length,Counter,"
        "RestSeconds,Loop,Defaults\r\n";
    write(folder.path() / "screens.pup",
          "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\r\n"
          "2,Backglass,,,0,ForceBack,100,\r\n"
          "11,Main,main,,0,Show,100,\"2,10,10,80,60\"\r\n");
    write(folder.path() / "playlists.pup",
          "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\r\n"
          "11,main,,0,0,100,1\r\n0,PuPOverlays,,0,30,100,0\r\n");
    write(folder.path() / "triggers.pup",
          triggerHeader + "1,1,Startupoverlay,D0,2,PuPOverlays,guys.png,,,,,,,0\r\n"
                          "2,1,scene,D1,11,main,m.mp4,,1,,,,,0\r\n");
    write(folder.path() / "main" / "m.mp4", "main");
    write(folder.path() / "PuPOverlays" / "guys.png", "guys");
    write(folder.path() / "PuPOverlays" / "slim.png", "slim");
    std::vector<model::Asset> assets;
    for (const auto& entry : fs::recursive_directory_iterator(folder.path())) {
        if (entry.is_regular_file()) {
            model::Asset asset;
            asset.path = "pack/" + io::utf8FromPath(fs::relative(entry.path(), folder.path()));
            asset.sourceFile = entry.path();
            assets.push_back(asset);
        }
    }
    const auto window = runtime::PupWindow::Backglass;
    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    const auto packOf = [](const std::vector<model::Asset>& from) {
        return runtime::readPupPack(from, "pack/");
    };
    const auto triggers = [&](const PupLayout& with, const std::vector<model::Asset>& from) {
        return io::writeCsv(packOf(runtime::applyPupOverlays(from, "pack/", with)).triggers.csv);
    };
    expect(runtime::pupOverlayImages(packOf(assets)) ==
               std::vector<std::string>{"PuPOverlays/guys.png", "PuPOverlays/slim.png"},
           "the pack's overlays");
    expect(runtime::pupWindowOverlay(packOf(assets), layout, window) == "PuPOverlays/guys.png",
           "the one its D0 trigger chooses");
    expect(triggers(layout, assets) == read(folder.path() / "triggers.pup"),
           "without a choice the triggers stay byte for byte");

    layout.backglass.overlay = "pupoverlays/SLIM.png";
    expect(triggers(layout, assets).find(
               "1,1,Startupoverlay,D0,2,PuPOverlays,slim.png,,,,,,,0\r\n2,1,scene") !=
               std::string::npos,
           "another one of the pack in its place, nothing else changed");
    layout.backglass.overlay = "";
    expect(triggers(layout, assets).find("1,0,Startupoverlay,D0") != std::string::npos,
           "none: the trigger is switched off");
    layout.backglass.overlay = "PuPOverlays/missing.png";
    expect(triggers(layout, assets) == read(folder.path() / "triggers.pup"),
           "one the pack does not have changes nothing");

    // Full screen is without the frame, unless an overlay is named.
    layout.backglass.overlay.reset();
    layout.fullscreen = {"11"};
    expect(runtime::pupOverlayGoes(packOf(assets), layout, window) &&
               triggers(layout, assets).find("1,0,Startupoverlay") != std::string::npos,
           "full screen takes the pack's overlay away");
    layout.backglass.overlay = "PuPOverlays/slim.png";
    expect(!runtime::pupOverlayGoes(packOf(assets), layout, window) &&
               triggers(layout, assets).find("D0,2,PuPOverlays,slim.png") != std::string::npos,
           "a named one stays");
    layout.fullscreen.clear();

    // The user's own.
    std::vector<model::Asset> own = assets;
    expect(runtime::addPupOverlay(own, "pack/", "slim.png", "slim") == "PuPOverlays/slim.png" &&
               own.size() == assets.size(),
           "the same picture is not added again");
    const std::string added = runtime::addPupOverlay(own, "pack/", "slim.png", "mine");
    expect(added == "PuPOverlays/slim-2.png" && own.size() == assets.size() + 1,
           "another picture of that name gets one of its own");
    layout.backglass.overlay = added;
    std::vector<std::string> encoded;
    const fs::path target = folder.path() / "out";
    const runtime::PupConvertReport report =
        runtime::convertPupPackAssets(own, "pack/", target, layout, fakeTools(&encoded));
    expect(report.failed.empty() && read(target / "PuPOverlays" / "slim-2.png") == "mine" &&
               read(target / "triggers.pup").find("PuPOverlays,slim-2.png") != std::string::npos,
           "the converted pack has the picture and shows it");
    const std::optional<PupLayout> back =
        runtime::parsePupScreensIni(read(target / runtime::kPupScreensIni));
    expect(back && back->backglass.overlay == added && !back->topper.overlay,
           "the folder remembers the overlay");
    layout.backglass.overlay = "";
    expect(runtime::parsePupScreensIni(runtime::writePupScreensIni(layout))->backglass.overlay ==
               std::string(),
           "and that there is none");

    // A pack without any overlay: the trigger and the playlist are made.
    std::vector<model::Asset> bare;
    for (const model::Asset& asset : assets) {
        if (asset.path == "pack/screens.pup" || asset.path == "pack/main/m.mp4") {
            bare.push_back(asset);
        }
    }
    layout.backglass.overlay = runtime::addPupOverlay(bare, "pack/", "../a\\b,c.PNG", "mine");
    expect(layout.backglass.overlay == "PuPOverlays/b,c.png", "a name without its folders");
    const runtime::PupPack made = packOf(runtime::applyPupOverlays(bare, "pack/", layout));
    expect(runtime::pupWindowOverlay(made, layout, window) == "PuPOverlays/b,c.png" &&
               runtime::pupPlaylistFolders(made) == std::vector<std::string>{"PuPOverlays"},
           "a pack without an overlay gets the trigger and the playlist for it");
}

void testFullscreenWithoutTheFrame()
{
    // A backglass whose own screen is the frame, the main video in it at 80% and two small
    // screens of the frame beside it, a screen placed in the main video.
    TemporaryFolder folder;
    write(folder.path() / "screens.pup",
          "ScreenNum,ScreenDes,PlayList,PlayFile,Loopit,Active,Priority,CustomPos\r\n"
          "2,Backglass,frame,,0,ForceBack,100,\r\n"
          "11,Main,main,,0,Show,100,\"2,10,10,80,60\"\r\n"
          "12,Main2,,,0,ForcePop,100,\"2,10,10,80,60\"\r\n"
          "13,Side,side,,0,Show,100,\"2,0,80,10,10\"\r\n"
          "14,Inset,inset,,0,Show,100,\"11,50,50,50,50\"\r\n");
    write(folder.path() / "playlists.pup",
          "ScreenNum,Folder,Des,AlphaSort,RestSeconds,Volume,Priority\r\n"
          "2,frame,,0,0,100,1\r\n11,main,,0,0,100,1\r\n13,side,,0,0,100,1\r\n"
          "14,inset,,0,0,100,1\r\n");
    write(folder.path() / "triggers.pup",
          "ID,Active,Descript,Trigger,ScreenNum,PlayList,PlayFile,Volume,Priority,Length,"
          "Counter,RestSeconds,Loop,Defaults\r\n");
    write(folder.path() / "frame" / "f.mp4", "frame");
    write(folder.path() / "main" / "m.mp4", "main");
    write(folder.path() / "side" / "s.mp4", "side");
    write(folder.path() / "inset" / "i.mp4", "inset");
    const runtime::PupPack pack = runtime::readPupPackFolder(folder.path());

    PupLayout layout;
    layout.backglass = monitor(1920, 1080);
    expect(runtime::pupMainScreens(pack, layout, runtime::PupWindow::Backglass) ==
               std::set<std::string>{"11", "12"},
           "the main video's screens: the largest and the one at the same place");

    layout.fullscreen = {"11", "12"};
    layout.fullscreenFit = runtime::PupFit::Fit;
    const runtime::PupConversionPlan plan = runtime::planPupConversion(pack, layout);
    std::map<std::string, runtime::PupScreenPlacement> placed;
    for (const runtime::PupScreenPlacement& placement : plan.placements) {
        placed[placement.screen] = placement;
    }
    expect(placed.count("11") && placed["11"].fullscreen && placed["11"].x == 0 &&
               placed["11"].width == 1920 && placed["11"].height == 1080,
           "the main video on the whole window");
    expect(placed.count("14") && placed["14"].x == 960 && placed["14"].width == 960,
           "a screen placed in it follows it");
    expect(placed.count("2") && !placed.count("13"),
           "the window's own screen stays behind, the frame's side screen goes");
    std::map<std::string, runtime::PupFilePlan> files;
    for (const runtime::PupFilePlan& item : plan.files) {
        files[item.file] = item;
    }
    expect(files["main/m.mp4"].action == PupFileAction::Convert &&
               files["main/m.mp4"].width == 1920 && files["main/m.mp4"].fit == runtime::PupFit::Fit,
           "the main video encoded at the window's size, fitted");
    expect(files["side/s.mp4"].action == PupFileAction::LeaveOut, "the side screen's video goes");
    expect(files["frame/f.mp4"].fit == runtime::PupFit::Stretch,
           "the window's own screen keeps its way");
    const std::string screens = io::writeCsv(plan.screens.csv);
    expect(screens.find("11,Main,main,,0,Show,100,\"2,0,0,100,100\"") != std::string::npos ||
               screens.find("11,Main,main,,0,Show,100,2,0,0,100,100") != std::string::npos,
           "screens.pup places the main video on the whole window");
    expect(std::find(plan.screensOff.begin(), plan.screensOff.end(), "13") !=
               plan.screensOff.end(),
           "the side screen is switched off");

    runtime::PupMediaInfo source;
    source.video = true;
    source.frameRate = 25;
    const auto filter = [&](runtime::PupFit fit) {
        const std::vector<std::string> arguments =
            runtime::pupEncodeArguments("in.mp4", "out.mp4", 1920, 1080, source, fit);
        const auto found = std::find(arguments.begin(), arguments.end(), "-vf");
        return found == arguments.end() ? std::string() : *(found + 1);
    };
    expect(filter(runtime::PupFit::Fill).find("force_original_aspect_ratio=increase") !=
                   std::string::npos &&
               filter(runtime::PupFit::Fill).find(",crop=1920:1080") != std::string::npos,
           "fill: scaled to cover the window, the edges cut");
    expect(filter(runtime::PupFit::Fit).find("force_original_aspect_ratio=decrease") !=
                   std::string::npos &&
               filter(runtime::PupFit::Fit).find(",pad=1920:1080:") != std::string::npos,
           "fit: scaled into the window, black bars");
    expect(filter(runtime::PupFit::Stretch).find("crop") == std::string::npos &&
               filter(runtime::PupFit::Stretch).find("pad") == std::string::npos,
           "stretch as PUP does");
}

} // namespace ppucconfig::test

void runPupConvertTests()
{
    using namespace ppucconfig::test;
    testPlacesTheScreensTheLayoutShows();
    testBackglassFallsBackToScreenSix();
    testPlansEveryFile();
    testIgnoresThePlaylistsScreenOfAPlayedFile();
    testReadsFfprobe();
    testEncodesForThePis();
    testEncodesForThePi3();
    testLayoutText();
    testConvertsIntoAFolder();
    testMachineLayout();
    testExportLeavesPacksForConverting();
    testReadsADownloadedPack();
    testFullscreenWithoutTheFrame();
    testOverlays();
    testRealFfmpeg(ppucconfig::runtime::PupCodec::Hevc);
    testRealFfmpeg(ppucconfig::runtime::PupCodec::H264);
    std::cout << "checked: PUP packs converted for a machine\n";
}
