#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "runtime/PupPack.h"
#include "text/Message.h"

namespace ppucconfig::runtime {

// A PUP pack converted for one machine on a Raspberry Pi (dmd-zedmdos' LIBVPXHOST_PLAN.md,
// phase 3, "Pack conversion"): every video it shows re-encoded in the codec that Pi decodes in
// hardware (PupCodec), at exactly the pixel size it is shown at, and nothing of the screens the
// machine does not show.
//
// VPX's PUP plugin draws three windows (plugins/pup/PUPManager.cpp): the Topper from screen 0,
// the Backglass from screen 2 (6 when 2 has nothing), the score view (FullDMD) from screen 5
// (1 when 5 has nothing). Every other screen is placed into one of them by its CustomPos,
// "<parent>,x,y,width,height" in percent of the parent, or not shown at all.

enum class PupWindow { Backglass, ScoreView, Topper };

// One window of the machine: shown on a monitor of that size, or not at all.
struct PupMonitor {
    bool shown = false;
    int width = 0;
    int height = 0;
    // The picture laid over the window from the start (runtime/PupOverlay.h), relative to the
    // pack's folder: nothing for the pack's own choice, empty for none.
    std::optional<std::string> overlay = std::nullopt;
};

// How a video goes into a rectangle of another shape: stretched as PUP does (the pack's own
// rectangles have the videos' shape), filling it and cut at the edges, or whole with black bars.
enum class PupFit { Stretch, Fill, Fit };

// The codec the machine's Raspberry Pi decodes in hardware. No codec does for all of them: the
// Pi 5 has no H.264 decoder, the Pi 3 and the Zero 2 W none for HEVC. (The Pi 4 has both; HEVC
// is the one a pack then shares with a Pi 5.)
enum class PupCodec {
    // Raspberry Pi 4 and 5.
    Hevc,
    // Raspberry Pi 3 and Zero 2 W: at most 1920x1080 (or as many pixels in another shape), a
    // larger window gets a smaller video, which the Pi scales up.
    H264,
};

// "hevc", "h264": in ppuc-screens.ini, the machine's field "pupCodec" and on the command line.
[[nodiscard]] const char* pupCodecName(PupCodec codec);
[[nodiscard]] std::optional<PupCodec> parsePupCodec(const std::string& text);

struct PupLayout {
    PupCodec codec = PupCodec::Hevc;
    PupMonitor backglass;
    PupMonitor scoreView;
    PupMonitor topper;
    // Screens shown on their whole window instead of where the pack places them: the main videos
    // without the frame the pack draws around them, for a machine whose backbox has a frame of
    // its own around a monitor smaller than the backglass. The other screens placed in that
    // window (the frame's small side screens) are switched off; the window's own screen stays
    // behind them. Their videos are encoded as `fullscreenFit` says.
    std::set<std::string> fullscreen;
    PupFit fullscreenFit = PupFit::Fill;

    [[nodiscard]] const PupMonitor& monitor(PupWindow window) const;
    [[nodiscard]] PupMonitor& monitor(PupWindow window);
};

// The name in ppuc-screens.ini and on the command line ("Backglass", "ScoreView", "Topper").
[[nodiscard]] const char* pupWindowName(PupWindow window);
[[nodiscard]] const std::vector<PupWindow>& pupWindows();

// A screen the machine shows, and how big, in pixels.
struct PupScreenPlacement {
    std::string screen;
    PupWindow window = PupWindow::Backglass;
    // Where in its window, in pixels from the window's top left (for a preview).
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    // Shown on its whole window (PupLayout::fullscreen).
    bool fullscreen = false;
    // ScreenDes of screens.pup ("Topper", "BGmainvideos"), for people.
    std::string description;
};

// The screens of the pack the layout shows, roots first.
[[nodiscard]] std::vector<PupScreenPlacement> placePupScreens(const PupPack& pack,
                                                              const PupLayout& layout);

// The screens of the pack's main video in a window, the ones to show full screen: the largest
// screen placed in it (and those at the same place, a pack often has two there), the window's
// own screen not counted. Nothing when only the window's own screen is in it.
[[nodiscard]] std::set<std::string> pupMainScreens(const PupPack& pack, const PupLayout& layout,
                                                   PupWindow window);

enum class PupFileAction {
    // A video shown on a screen: re-encoded at `width` x `height`.
    Convert,
    // Copied as it is: images, sound, fonts, the pack's .pup files, videos of a screen that
    // only plays their sound.
    Copy,
    // Not in the converted pack: only played on screens the machine does not show, or a video
    // nothing plays.
    LeaveOut,
};

struct PupFilePlan {
    // Relative to the pack's folder, as in PupPack::files.
    std::string file;
    PupFileAction action = PupFileAction::Copy;
    int width = 0;
    int height = 0;
    PupFit fit = PupFit::Stretch;
    // The screens that play it, sorted.
    std::vector<std::string> screens;
};

struct PupConversionPlan {
    std::vector<PupFilePlan> files;
    std::vector<PupScreenPlacement> placements;
    // screens.pup with every screen the machine does not show switched Off.
    PackCsv screens;
    // The screens switched Off, in the order of screens.pup.
    std::vector<std::string> screensOff;
};

// Whether the file's extension is one of a video PUP plays.
[[nodiscard]] bool isPupVideo(const std::string& file);

[[nodiscard]] PupConversionPlan planPupConversion(const PupPack& pack, const PupLayout& layout);

// What ffprobe says of a file's first video stream and whether it has sound.
struct PupMediaInfo {
    bool video = false;
    std::string codec;
    std::string pixelFormat;
    std::string profile;
    int width = 0;
    int height = 0;
    double frameRate = 0;
    // As ffprobe gives it: 41 is H.264's level 4.1. 0 when it is not known.
    int level = 0;
    // Transparency: a pixel format with alpha, or WebM's alpha_mode tag (VP8/VP9 keep their
    // alpha beside the picture, and their pixel format does not show it).
    bool alpha = false;
    bool audio = false;
};

// The encoding the Pis decode in hardware: HEVC Main or H.264 High, 4:2:0, 8 bit, BT.709 limited
// range, at most 30 frames a second, a keyframe every second, closed GOPs, MP4 with the index
// first; sound AAC-LC at 48 kHz stereo, the rate of ppuc-media's mixer. H.264 with a capped bit
// rate and few reference frames: a Zero 2 W's decoder has little memory, and PUP runs several.
inline constexpr int kPupMaxFrameRate = 30;
inline constexpr int kPupCrf = 24;
inline constexpr int kPupH264Crf = 20;
// The profile's name in the manifest: a change of it converts a pack again.
[[nodiscard]] const char* pupProfileVersion(PupCodec codec);

// The size a video shown at `width` x `height` is encoded at: the same, but for H.264 no more
// than the decoder takes (1920 either way, 1080p's number of macroblocks), in the same shape.
struct PupVideoSize {
    int width = 0;
    int height = 0;
};
[[nodiscard]] PupVideoSize pupEncodeSize(int width, int height, PupCodec codec);

// The ffmpeg arguments that encode `input` into `output` (MP4, whatever its extension).
[[nodiscard]] std::vector<std::string> pupEncodeArguments(const std::filesystem::path& input,
                                                          const std::filesystem::path& output,
                                                          int width, int height,
                                                          const PupMediaInfo& source,
                                                          PupFit fit = PupFit::Stretch,
                                                          PupCodec codec = PupCodec::Hevc);
// Whether a video is encoded as the profile asks at that size already, and is copied.
[[nodiscard]] bool pupVideoConforms(const PupMediaInfo& info, int width, int height,
                                    PupCodec codec = PupCodec::Hevc);

// What runs ffprobe and ffmpeg; the tests give their own.
struct PupMediaTools {
    std::function<std::optional<PupMediaInfo>(const std::filesystem::path&)> probe;
    // Runs ffmpeg with the arguments; false with its message when it fails.
    std::function<bool(const std::vector<std::string>&, std::string*)> encode;
};

// ffprobe and ffmpeg at those paths (or found in PATH when a path is empty). Empty functions
// when ffmpeg is not there or has no encoder for the codec (libx265, libx264), with the reason in
// `error`.
[[nodiscard]] PupMediaTools ffmpegPupTools(const std::filesystem::path& ffmpeg,
                                           const std::filesystem::path& ffprobe,
                                           text::Message* error,
                                           PupCodec codec = PupCodec::Hevc);

// ffprobe's "-of compact" lines read (for the tests).
[[nodiscard]] PupMediaInfo parsePupProbe(const std::string& output);

// The pack in a folder on disk (paths relative to it).
[[nodiscard]] PupPack readPupPackFolder(const std::filesystem::path& folder);

enum class PupFileState { Running, Converted, Copied, Unchanged, Failed };

// A step of a conversion: a file begun (Running), then the same file with its outcome. A last
// one without a file says everything is done.
struct PupConvertProgress {
    std::size_t done = 0;
    std::size_t total = 0;
    std::string file;
    PupFileState state = PupFileState::Running;
    // With an outcome: what ffprobe said of the source, where it was looked at (not for a file
    // that was only copied, or kept unchanged from a zip), and the sizes on disk, 0 when unknown.
    std::optional<PupMediaInfo> source;
    std::uintmax_t sourceBytes = 0;
    std::uintmax_t resultBytes = 0;
    // Why it failed.
    std::string message;
};

// "H.264 1280x720" for people, empty without a video.
[[nodiscard]] std::string describePupVideo(const PupMediaInfo& info);
[[nodiscard]] std::string describePupVideo(PupCodec codec, int width, int height);

struct PupConvertReport {
    std::size_t converted = 0;
    std::size_t copied = 0;
    // Converted or copied by an earlier run with the same source and settings.
    std::size_t unchanged = 0;
    std::vector<std::string> leftOut;
    // Videos with transparency, copied as they are: neither codec carries any here, so they
    // decode in software on the Pi.
    std::vector<std::string> alpha;
    // Files that failed, with ffmpeg's message.
    std::vector<std::pair<std::string, std::string>> failed;
    bool cancelled = false;
    std::vector<text::Message> notes;
};

// The pack in `source` converted into `target` for the layout. A second run into the same
// target converts and copies only what changed (the manifest `.ppuc-convert` in `target`) and
// removes what the layout no longer shows. Writes ppuc-screens.ini, the layout ppuc-dmd places
// the windows by. `cancel` is looked at between files.
[[nodiscard]] PupConvertReport convertPupPack(
    const std::filesystem::path& source, const std::filesystem::path& target,
    const PupLayout& layout, const PupMediaTools& tools,
    const std::function<void(const PupConvertProgress&)>& progress = {},
    const std::atomic<bool>* cancel = nullptr);

// The same for a pack among a game's assets (the files under `folder`, "pup/pupvideos/<name>/"),
// from files, zips or memory: what the USB stick export of a project uses. Without ffmpeg the
// videos are copied as they are, with a note.
[[nodiscard]] PupConvertReport convertPupPackAssets(
    const std::vector<model::Asset>& assets, const std::string& folder,
    const std::filesystem::path& target, const PupLayout& layout, const PupMediaTools& tools,
    const std::function<void(const PupConvertProgress&)>& progress = {},
    const std::atomic<bool>* cancel = nullptr);

// The machine's PUP windows from its monitors (the field "monitors", each with "pup":
// "Backglass", "ScoreView" or "Topper", and its width and height); nothing when no monitor
// shows one. A window on a monitor without a size is not shown. The codec is the machine's field
// "pupCodec".
[[nodiscard]] std::optional<PupLayout> machinePupLayout(const model::Game& game);

// ppuc-screens.ini for the layout and back; ppuc-dmd reads the windows and their sizes, the rest
// is for converting into the folder again.
inline constexpr const char* kPupScreensIni = "ppuc-screens.ini";
[[nodiscard]] std::string writePupScreensIni(const PupLayout& layout);
[[nodiscard]] std::optional<PupLayout> parsePupScreensIni(const std::string& text);

// "1920x1080" or "off" (case ignored); nothing for anything else.
[[nodiscard]] std::optional<PupMonitor> parsePupMonitor(const std::string& text);

} // namespace ppucconfig::runtime
