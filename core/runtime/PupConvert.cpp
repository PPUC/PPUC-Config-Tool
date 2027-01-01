#include "runtime/PupConvert.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

#include "io/Csv.h"
#include "io/Process.h"
#include "io/Utf8Path.h"
#include "project/ProjectFile.h"
#include "runtime/PupOverlay.h"

namespace ppucconfig::runtime {

namespace fs = std::filesystem;

namespace {

constexpr const char* kManifest = ".ppuc-convert";
// What the converter writes beside a file while ffmpeg encodes it.
constexpr const char* kPartSuffix = ".ppuc-part";

std::string trim(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string extension(const std::string& file)
{
    const std::size_t slash = file.find_last_of('/');
    const std::size_t dot = file.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
        return {};
    }
    return lower(file.substr(dot + 1));
}

bool isPupAudio(const std::string& file)
{
    static const std::set<std::string> audio = {"mp3", "ogg", "wav", "m4a", "aac", "flac", "opus"};
    return audio.count(extension(file)) > 0;
}

// A number of a field as PUP reads it; `fallback` for anything else.
long number(const std::string& text, long fallback)
{
    const std::string value = trim(text);
    if (value.empty()) {
        return fallback;
    }
    std::size_t used = 0;
    try {
        const long result = std::stol(value, &used);
        return used == value.size() ? result : fallback;
    } catch (...) {
        return fallback;
    }
}

double decimal(const std::string& text, double fallback)
{
    const std::string value = trim(text);
    try {
        std::size_t used = 0;
        const double result = std::stod(value, &used);
        return used == value.size() ? result : fallback;
    } catch (...) {
        return fallback;
    }
}

std::vector<std::pair<std::size_t, const io::CsvLine*>> rowsOf(const PackCsv& file)
{
    std::vector<std::pair<std::size_t, const io::CsvLine*>> rows;
    for (const std::size_t index : file.csv.rows()) {
        rows.emplace_back(index, &file.csv.lines[index]);
    }
    return rows;
}

int even(double value)
{
    const int rounded = static_cast<int>(std::lround(value));
    return std::max(2, rounded - rounded % 2);
}

// A screen as PUP builds its tree: its mode and where CustomPos puts it.
struct ScreenNode {
    std::string mode;
    std::string description;
    long parent = -1;
    double x = 0, y = 0, width = 100, height = 100;
};

struct ScreenTree {
    std::map<long, ScreenNode> nodes;
    std::map<long, std::vector<long>> children;

    [[nodiscard]] bool drawn(long screen) const
    {
        const auto found = nodes.find(screen);
        if (found == nodes.end()) {
            return false;
        }
        const std::string mode = lower(found->second.mode);
        return mode != "off" && mode != "musiconly";
    }

    [[nodiscard]] bool hasParent(long screen) const
    {
        const auto found = nodes.find(screen);
        return found != nodes.end() && found->second.parent >= 0 && found->second.parent != screen;
    }

    [[nodiscard]] long top(long screen) const
    {
        std::set<long> seen;
        while (hasParent(screen) && seen.insert(screen).second) {
            screen = nodes.at(screen).parent;
        }
        return screen;
    }

    // PUPManager's isUsableRoot.
    [[nodiscard]] bool usableRoot(long root) const
    {
        if (!nodes.count(root)) {
            return false;
        }
        const bool hasChildren = children.count(root) && !children.at(root).empty();
        if (hasParent(root)) {
            if (!hasChildren) {
                return false;
            }
            switch (top(root)) {
            case 0: case 1: case 2: case 5: case 6:
                return false;
            default:
                break;
            }
        }
        for (const auto& [screen, node] : nodes) {
            if (!drawn(screen)) {
                continue;
            }
            std::set<long> seen;
            long at = screen;
            while (seen.insert(at).second) {
                if (at == root) {
                    return true;
                }
                if (!hasParent(at)) {
                    break;
                }
                at = nodes.at(at).parent;
            }
        }
        return false;
    }
};

ScreenTree screenTree(const PupPack& pack)
{
    ScreenTree tree;
    for (const auto& [index, line] : rowsOf(pack.screens)) {
        const long screen = number(line->field(kScreenNumber), -1);
        if (screen < 0 || line->fields.size() < 6) {
            continue;
        }
        ScreenNode node;
        node.mode = trim(line->field(kScreenMode));
        node.description = trim(line->field(kScreenDescription));
        if (node.description.size() >= 2 && node.description.front() == '"' &&
            node.description.back() == '"') {
            node.description = node.description.substr(1, node.description.size() - 2);
        }
        const std::vector<std::string> parts = io::splitCsvLine(line->field(kScreenCustomPos));
        if (parts.size() >= 5) {
            const long parent = number(parts[0], -1);
            // 99 and above are PinUP's own placements, which VPX does not implement.
            if (parent >= 0 && parent < 99) {
                node.parent = parent;
                node.x = decimal(parts[1], 0);
                node.y = decimal(parts[2], 0);
                node.width = decimal(parts[3], 100);
                node.height = decimal(parts[4], 100);
            }
        }
        // A later definition replaces an earlier one, as in PUPManager::AddScreen.
        tree.nodes[screen] = node;
    }
    // A parent that screens.pup lacks is made by PUP as a ForceBack screen of its own.
    std::vector<long> missing;
    for (const auto& [screen, node] : tree.nodes) {
        if (node.parent >= 0 && !tree.nodes.count(node.parent)) {
            missing.push_back(node.parent);
        }
    }
    for (const long parent : missing) {
        tree.nodes[parent].mode = "ForceBack";
    }
    for (const auto& [screen, node] : tree.nodes) {
        if (node.parent >= 0 && node.parent != screen) {
            tree.children[node.parent].push_back(screen);
        }
    }
    return tree;
}

std::string fileKey(const std::string& file)
{
    return lower(file);
}

std::map<std::string, std::string> readManifest(const fs::path& target)
{
    std::map<std::string, std::string> manifest;
    std::ifstream in(target / kManifest, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        const std::size_t tab = line.find('\t');
        if (tab != std::string::npos) {
            manifest[line.substr(0, tab)] = line.substr(tab + 1);
        }
    }
    return manifest;
}

void writeManifest(const fs::path& target, const std::map<std::string, std::string>& manifest)
{
    std::ofstream out(target / kManifest, std::ios::binary | std::ios::trunc);
    for (const auto& [file, key] : manifest) {
        out << file << '\t' << key << '\n';
    }
}

bool writeFile(const fs::path& path, const std::string& bytes)
{
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << bytes;
    return static_cast<bool>(out);
}

} // namespace

const PupMonitor& PupLayout::monitor(PupWindow window) const
{
    switch (window) {
    case PupWindow::ScoreView:
        return scoreView;
    case PupWindow::Topper:
        return topper;
    case PupWindow::Backglass:
        break;
    }
    return backglass;
}

PupMonitor& PupLayout::monitor(PupWindow window)
{
    return const_cast<PupMonitor&>(static_cast<const PupLayout&>(*this).monitor(window));
}

const char* pupWindowName(PupWindow window)
{
    switch (window) {
    case PupWindow::ScoreView:
        return "ScoreView";
    case PupWindow::Topper:
        return "Topper";
    case PupWindow::Backglass:
        break;
    }
    return "Backglass";
}

const std::vector<PupWindow>& pupWindows()
{
    static const std::vector<PupWindow> windows = {PupWindow::Backglass, PupWindow::ScoreView,
                                                   PupWindow::Topper};
    return windows;
}

bool isPupVideo(const std::string& file)
{
    static const std::set<std::string> video = {"mp4", "m4v", "mov", "avi",  "mkv", "webm",
                                                "f4v", "flv", "wmv", "mpg", "mpeg", "ts"};
    return video.count(extension(file)) > 0;
}

std::vector<PupScreenPlacement> placePupScreens(const PupPack& pack, const PupLayout& layout)
{
    const ScreenTree tree = screenTree(pack);
    std::vector<PupScreenPlacement> placements;
    std::set<long> placed;
    for (const PupWindow window : pupWindows()) {
        const PupMonitor& monitor = layout.monitor(window);
        if (!monitor.shown || monitor.width <= 0 || monitor.height <= 0) {
            continue;
        }
        long root = -1;
        switch (window) {
        case PupWindow::Topper:
            root = 0;
            break;
        case PupWindow::Backglass:
            root = tree.usableRoot(2) ? 2 : 6;
            break;
        case PupWindow::ScoreView:
            root = tree.usableRoot(5) ? 5 : 1;
            break;
        }
        if (!tree.usableRoot(root)) {
            continue;
        }
        struct Pending {
            long screen;
            double x;
            double y;
            double width;
            double height;
        };
        const double windowWidth = static_cast<double>(monitor.width);
        const double windowHeight = static_cast<double>(monitor.height);
        // Whether a screen of this window is shown full screen: then it alone (with what is
        // placed in it) stands before the window's own screen.
        bool anyFullscreen = false;
        {
            std::vector<long> walk = {root};
            std::set<long> seen;
            for (std::size_t i = 0; i < walk.size(); ++i) {
                if (!seen.insert(walk[i]).second) {
                    continue;
                }
                if (walk[i] != root && layout.fullscreen.count(std::to_string(walk[i]))) {
                    anyFullscreen = true;
                }
                // One by one: GCC 13 takes insert(end, ...) of a vector into itself's growth for
                // an overflow (-Wstringop-overflow) at -O3.
                if (const auto found = tree.children.find(walk[i]); found != tree.children.end()) {
                    for (const long child : found->second) {
                        walk.push_back(child);
                    }
                }
            }
        }
        std::vector<Pending> queue = {{root, 0.0, 0.0, windowWidth, windowHeight}};
        std::vector<bool> insideFullscreen = {false};
        for (std::size_t i = 0; i < queue.size(); ++i) {
            Pending at = queue[i];
            const bool inside = insideFullscreen[i];
            const bool full = at.screen != root &&
                              layout.fullscreen.count(std::to_string(at.screen)) > 0;
            if (full) {
                at = {at.screen, 0.0, 0.0, windowWidth, windowHeight};
            }
            const bool dropped = anyFullscreen && at.screen != root && !full && !inside;
            if (!tree.drawn(at.screen) || !placed.insert(at.screen).second) {
                continue;
            }
            if (dropped) {
                // A screen of the frame: not shown, but a fullscreen screen may be placed in it.
                if (const auto found = tree.children.find(at.screen);
                    found != tree.children.end()) {
                    for (const long child : found->second) {
                        queue.push_back({child, 0.0, 0.0, 0.0, 0.0});
                        insideFullscreen.push_back(false);
                    }
                }
                continue;
            }
            PupScreenPlacement placement;
            placement.fullscreen = full;
            if (const auto node = tree.nodes.find(at.screen); node != tree.nodes.end()) {
                placement.description = node->second.description;
            }
            placement.screen = std::to_string(at.screen);
            placement.window = window;
            placement.x = static_cast<int>(std::lround(at.x));
            placement.y = static_cast<int>(std::lround(at.y));
            placement.width = even(at.width);
            placement.height = even(at.height);
            placements.push_back(placement);
            if (const auto found = tree.children.find(at.screen); found != tree.children.end()) {
                for (const long child : found->second) {
                    const ScreenNode& node = tree.nodes.at(child);
                    queue.push_back({child, at.x + at.width * node.x / 100.0,
                                     at.y + at.height * node.y / 100.0,
                                     at.width * node.width / 100.0,
                                     at.height * node.height / 100.0});
                    insideFullscreen.push_back(full || inside);
                }
            }
        }
    }
    return placements;
}

std::set<std::string> pupMainScreens(const PupPack& pack, const PupLayout& layout,
                                     PupWindow window)
{
    PupLayout only;
    only.monitor(window) = layout.monitor(window);
    const std::vector<PupScreenPlacement> placements = placePupScreens(pack, only);
    const PupScreenPlacement* largest = nullptr;
    for (std::size_t i = 1; i < placements.size(); ++i) {
        if (!largest || placements[i].width * placements[i].height >
                            largest->width * largest->height) {
            largest = &placements[i];
        }
    }
    std::set<std::string> screens;
    if (!largest) {
        return screens;
    }
    for (std::size_t i = 1; i < placements.size(); ++i) {
        const PupScreenPlacement& other = placements[i];
        if (std::abs(other.x - largest->x) <= 2 && std::abs(other.y - largest->y) <= 2 &&
            std::abs(other.width - largest->width) <= 2 &&
            std::abs(other.height - largest->height) <= 2) {
            screens.insert(other.screen);
        }
    }
    return screens;
}

PupConversionPlan planPupConversion(const PupPack& pack, const PupLayout& layout)
{
    PupConversionPlan plan;
    plan.placements = placePupScreens(pack, layout);
    const ScreenTree tree = screenTree(pack);

    std::map<std::string, const PupScreenPlacement*> placementOf;
    for (const PupScreenPlacement& placement : plan.placements) {
        placementOf[placement.screen] = &placement;
    }

    // Every file the pack plays, with the screens that play it.
    std::map<std::string, std::set<std::string>> playedOn;
    auto play = [&](const std::string& screenText, const std::string& playlist,
                    const std::string& file) {
        const long screenNumber = number(screenText, -1);
        if (screenNumber < 0 || trim(playlist).empty()) {
            return;
        }
        const std::string screen = std::to_string(screenNumber);
        const std::vector<std::string> files = pupPlaylistFiles(pack, trim(playlist));
        for (const std::string& name : files) {
            if (trim(file).empty() || sameNameIgnoringCase(name, trim(file))) {
                // The pack's own spelling of the path, which the playlist's folder may differ
                // from in case.
                const std::string wanted = lower(trim(playlist) + "/" + name);
                for (const std::string& packFile : pack.files) {
                    if (lower(packFile) == wanted) {
                        playedOn[fileKey(packFile)].insert(screen);
                    }
                }
            }
        }
    };
    for (const auto& [index, line] : rowsOf(pack.screens)) {
        play(line->field(kScreenNumber), line->field(kScreenPlaylist), line->field(kScreenFile));
    }
    for (const auto& [index, line] : rowsOf(pack.triggers)) {
        if (number(line->field(kTriggerActive), 0) != 1) {
            continue;
        }
        const std::string action = trim(line->field(kTriggerAction));
        // PlaySSF and CustomFunc use the playlist and file columns for other things.
        if (sameNameIgnoringCase(action, "PlaySSF") || sameNameIgnoringCase(action, "CustomFunc")) {
            continue;
        }
        play(line->field(kTriggerScreen), line->field(kTriggerPlaylist),
             line->field(kTriggerFile));
    }
    // PUP ignores the screen a playlist names: what a trigger or a screen plays, it plays on that
    // one's screen, and many packs name 0, the topper, for every playlist. A file nothing plays
    // belongs where the others of its playlist are played; the playlist's own screen only says
    // something when nothing plays any of them.
    const std::map<std::string, std::set<std::string>> played = std::exchange(playedOn, {});
    const auto folderOf = [](const std::string& file) {
        return file.substr(0, file.find_last_of('/') + 1);
    };
    std::map<std::string, std::set<std::string>> folderPlayedOn;
    for (const auto& [file, screens] : played) {
        folderPlayedOn[folderOf(file)].insert(screens.begin(), screens.end());
    }
    for (const auto& [index, line] : rowsOf(pack.playlists)) {
        play(line->field(kPlaylistScreen), line->field(kPlaylistFolder), {});
    }
    for (auto& [file, screens] : playedOn) {
        if (const auto others = folderPlayedOn.find(folderOf(file));
            others != folderPlayedOn.end()) {
            screens = others->second;
        }
    }
    for (const auto& [file, screens] : played) {
        playedOn[file] = screens;
    }

    for (const std::string& file : pack.files) {
        PupFilePlan item;
        item.file = file;
        const auto found = playedOn.find(fileKey(file));
        if (found != playedOn.end()) {
            item.screens.assign(found->second.begin(), found->second.end());
        }
        bool shown = false;
        bool heard = false;
        for (const std::string& screen : item.screens) {
            if (const auto at = placementOf.find(screen); at != placementOf.end()) {
                shown = true;
                item.width = std::max(item.width, at->second->width);
                item.height = std::max(item.height, at->second->height);
                if (at->second->fullscreen) {
                    item.fit = layout.fullscreenFit;
                }
            } else if (const auto node = tree.nodes.find(number(screen, -1));
                       node != tree.nodes.end() && lower(node->second.mode) == "musiconly") {
                heard = true;
            }
        }
        if (lower(file).rfind("pupcapture/", 0) == 0) {
            // The DMD images the D triggers match: whatever screen a pack lists them as the
            // playlist of (often the topper, a pack's way to keep PinUP from playing them), they
            // are the triggers' and stay.
            item.action = PupFileAction::Copy;
        } else if (isPupVideo(file)) {
            item.action = shown ? PupFileAction::Convert
                                : (heard ? PupFileAction::Copy : PupFileAction::LeaveOut);
        } else if (!item.screens.empty()) {
            // An image or a sound a screen plays: only where the machine shows or plays it.
            item.action = (shown || (heard && isPupAudio(file))) ? PupFileAction::Copy
                                                                  : PupFileAction::LeaveOut;
        } else {
            // The pack's .pup files, fonts, overlays: kept.
            item.action = PupFileAction::Copy;
        }
        if (item.action != PupFileAction::Convert) {
            item.width = 0;
            item.height = 0;
            item.fit = PupFit::Stretch;
        } else {
            const PupVideoSize size = pupEncodeSize(item.width, item.height, layout.codec);
            item.width = size.width;
            item.height = size.height;
        }
        plan.files.push_back(std::move(item));
    }

    plan.screens = pack.screens;
    std::set<std::string> shownScreens;
    for (const PupScreenPlacement& placement : plan.placements) {
        shownScreens.insert(placement.screen);
    }
    for (const std::size_t index : plan.screens.csv.rows()) {
        io::CsvLine& line = plan.screens.csv.lines[index];
        const long screen = number(line.field(kScreenNumber), -1);
        if (screen < 0 || line.fields.size() < 6) {
            continue;
        }
        const std::string mode = lower(trim(line.field(kScreenMode)));
        if (const auto placed = placementOf.find(std::to_string(screen));
            placed != placementOf.end() && placed->second->fullscreen) {
            // On the whole of its window's own screen, which PUP places it in.
            std::string root;
            for (const PupScreenPlacement& placement : plan.placements) {
                if (placement.window == placed->second->window) {
                    root = placement.screen;
                    break;
                }
            }
            line.set(kScreenCustomPos, root + ",0,0,100,100");
        }
        if (mode == "off" || mode == "musiconly" || shownScreens.count(std::to_string(screen))) {
            continue;
        }
        line.set(kScreenMode, "Off");
        plan.screensOff.push_back(std::to_string(screen));
    }
    return plan;
}

const char* pupCodecName(PupCodec codec)
{
    return codec == PupCodec::H264 ? "h264" : "hevc";
}

std::optional<PupCodec> parsePupCodec(const std::string& text)
{
    const std::string name = lower(trim(text));
    for (const PupCodec codec : {PupCodec::Hevc, PupCodec::H264}) {
        if (name == pupCodecName(codec)) {
            return codec;
        }
    }
    return std::nullopt;
}

const char* pupProfileVersion(PupCodec codec)
{
    return codec == PupCodec::H264 ? "h264-high-1" : "hevc-main-1";
}

PupVideoSize pupEncodeSize(int width, int height, PupCodec codec)
{
    if (codec != PupCodec::H264 || width <= 0 || height <= 0) {
        return {width, height};
    }
    // 1080p: the 8160 macroblocks level 4.1 takes 30 times a second.
    constexpr int kMaxSide = 1920;
    constexpr int kMaxMacroblocks = 120 * 68;
    const auto fits = [](int w, int h) {
        return w <= kMaxSide && h <= kMaxSide &&
               ((w + 15) / 16) * ((h + 15) / 16) <= kMaxMacroblocks;
    };
    PupVideoSize size{width, height};
    for (int side = std::min(std::max(width, height), kMaxSide);
         !fits(size.width, size.height) && side > 16; side -= 2) {
        const double scale = static_cast<double>(side) / std::max(width, height);
        size.width = std::max(2, static_cast<int>(std::lround(width * scale / 2)) * 2);
        size.height = std::max(2, static_cast<int>(std::lround(height * scale / 2)) * 2);
    }
    return size;
}

bool pupVideoConforms(const PupMediaInfo& info, int width, int height, PupCodec codec)
{
    const std::string profile = lower(info.profile);
    if (codec == PupCodec::H264) {
        // Level 4.2 is as far as the Pi 3's decoder goes.
        if (info.codec != "h264" || info.level > 42 ||
            (profile != "high" && profile != "main" && profile != "constrained baseline")) {
            return false;
        }
    } else if (info.codec != "hevc" || profile != "main") {
        return false;
    }
    return info.video && !info.alpha && info.pixelFormat == "yuv420p" && info.width == width &&
           info.height == height &&
           info.frameRate > 0 && info.frameRate <= kPupMaxFrameRate + 0.01;
}

std::vector<std::string> pupEncodeArguments(const fs::path& input, const fs::path& output,
                                            int width, int height, const PupMediaInfo& source,
                                            PupFit fit, PupCodec codec)
{
    const bool capped = source.frameRate <= 0 || source.frameRate > kPupMaxFrameRate + 0.01;
    const double frameRate = capped ? kPupMaxFrameRate : source.frameRate;
    const int keyframes = std::max(1, static_cast<int>(std::lround(frameRate)));
    // Level 4.1 takes 2048x1088 at 30 frames a second; a larger monitor needs 5.1.
    const char* level = width * height <= 2048 * 1088 ? "4.1" : "5.1";

    const std::string size = std::to_string(width) + ":" + std::to_string(height);
    std::string filter = "scale=" + size;
    if (fit == PupFit::Fill) {
        filter += ":force_original_aspect_ratio=increase:force_divisible_by=2";
    } else if (fit == PupFit::Fit) {
        filter += ":force_original_aspect_ratio=decrease:force_divisible_by=2";
    }
    filter += ":flags=lanczos:out_color_matrix=bt709:out_range=tv";
    if (fit == PupFit::Fill) {
        filter += ",crop=" + size;
    } else if (fit == PupFit::Fit) {
        filter += ",pad=" + size + ":(ow-iw)/2:(oh-ih)/2:black";
    }
    filter += ",setsar=1";
    if (capped) {
        filter += ",fps=" + std::to_string(kPupMaxFrameRate);
    }
    filter += ",format=yuv420p";
    const std::string x265 = "keyint=" + std::to_string(keyframes) +
                             ":min-keyint=" + std::to_string(keyframes) +
                             ":scenecut=0:open-gop=0:level-idc=" + level +
                             ":colorprim=bt709:transfer=bt709:colormatrix=bt709:range=limited"
                             ":log-level=error";

    std::vector<std::string> arguments = {"-hide_banner", "-loglevel", "error", "-nostdin", "-y",
                                          "-i", io::utf8FromPath(input), "-map", "0:v:0"};
    if (source.audio) {
        arguments.insert(arguments.end(), {"-map", "0:a:0"});
    }
    if (codec == PupCodec::H264) {
        const bool large = width * height > 1280 * 720;
        const std::string x264 = "keyint=" + std::to_string(keyframes) +
                                 ":min-keyint=" + std::to_string(keyframes) +
                                 ":scenecut=0:open-gop=0:ref=2:bframes=2:b-pyramid=none";
        arguments.insert(arguments.end(),
                         {"-vf", filter, "-c:v", "libx264", "-preset", "slow", "-crf",
                          std::to_string(kPupH264Crf), "-maxrate", large ? "8M" : "5M", "-bufsize",
                          large ? "16M" : "10M", "-profile:v", "high", "-level:v", "4.1",
                          "-x264-params", x264});
    } else {
        arguments.insert(arguments.end(),
                         {"-vf", filter, "-c:v", "libx265", "-preset", "slow", "-crf",
                          std::to_string(kPupCrf), "-profile:v", "main", "-tag:v", "hvc1",
                          "-x265-params", x265});
    }
    arguments.insert(arguments.end(), {"-color_primaries", "bt709", "-color_trc", "bt709",
                                       "-colorspace", "bt709", "-color_range", "tv"});
    if (source.audio) {
        arguments.insert(arguments.end(),
                         {"-c:a", "aac", "-b:a", "160k", "-ar", "48000", "-ac", "2"});
    } else {
        arguments.push_back("-an");
    }
    arguments.insert(arguments.end(),
                     {"-movflags", "+faststart", "-f", "mp4", io::utf8FromPath(output)});
    return arguments;
}

PupMediaInfo parsePupProbe(const std::string& output)
{
    PupMediaInfo info;
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        std::map<std::string, std::string> fields;
        std::size_t start = 0;
        while (start <= line.size()) {
            std::size_t end = line.find('|', start);
            if (end == std::string::npos) {
                end = line.size();
            }
            const std::string field = line.substr(start, end - start);
            if (const std::size_t equals = field.find('='); equals != std::string::npos) {
                fields[lower(trim(field.substr(0, equals)))] = trim(field.substr(equals + 1));
            }
            start = end + 1;
        }
        const std::string type = fields["codec_type"];
        if (type == "audio") {
            info.audio = true;
            continue;
        }
        // The first video stream that is a picture, not an attached cover image.
        if (type != "video" || info.video || fields["disposition:attached_pic"] == "1") {
            continue;
        }
        info.video = true;
        info.codec = lower(fields["codec_name"]);
        info.profile = fields["profile"];
        info.pixelFormat = lower(fields["pix_fmt"]);
        info.level = static_cast<int>(std::max(0L, number(fields["level"], 0)));
        info.width = static_cast<int>(number(fields["width"], 0));
        info.height = static_cast<int>(number(fields["height"], 0));
        for (const char* key : {"avg_frame_rate", "r_frame_rate"}) {
            const std::string rate = fields[key];
            const std::size_t slash = rate.find('/');
            const double numerator = decimal(rate.substr(0, slash), 0);
            const double denominator =
                slash == std::string::npos ? 1 : decimal(rate.substr(slash + 1), 0);
            if (numerator > 0 && denominator > 0) {
                info.frameRate = numerator / denominator;
                break;
            }
        }
        const std::string& format = info.pixelFormat;
        const auto has = [&](const char* part) { return format.find(part) != std::string::npos; };
        const bool alphaFormat = format.rfind("yuva", 0) == 0 || format.rfind("gbrap", 0) == 0 ||
                                 has("rgba") || has("argb") || has("bgra") || has("abgr") ||
                                 format == "ya8" || format == "ya16be" || format == "ya16le";
        info.alpha = alphaFormat || fields["tag:alpha_mode"] == "1" ||
                     fields["tag:alpha_mode"] == "true";
    }
    return info;
}

namespace {

const char* encoderOf(PupCodec codec)
{
    return codec == PupCodec::H264 ? "libx264" : "libx265";
}

} // namespace

PupMediaTools ffmpegPupTools(const fs::path& ffmpegPath, const fs::path& ffprobePath,
                             text::Message* error, PupCodec codec)
{
    PupMediaTools tools;
    fs::path ffmpeg = ffmpegPath.empty() ? io::findProgram("ffmpeg") : ffmpegPath;
    if (ffmpeg.empty()) {
        if (error) {
            *error = text::message(QT_TRANSLATE_NOOP(
                "ppucconfig::core", "ffmpeg was not found: install it, or set where it is."));
        }
        return tools;
    }
    fs::path ffprobe = ffprobePath;
    if (ffprobe.empty()) {
        const fs::path sibling = ffmpeg.parent_path() / ffmpeg.filename().string().replace(
                                                           0, std::string("ffmpeg").size(),
                                                           "ffprobe");
        std::error_code exists;
        ffprobe = ffmpeg.has_parent_path() && fs::is_regular_file(sibling, exists)
                      ? sibling
                      : io::findProgram("ffprobe");
    }
    if (ffprobe.empty()) {
        if (error) {
            *error = text::message(QT_TRANSLATE_NOOP(
                "ppucconfig::core", "ffprobe was not found beside ffmpeg (%1)."),
                io::utf8FromPath(ffmpeg));
        }
        return tools;
    }
    const io::ProcessResult encoders = io::runProcess(ffmpeg, {"-hide_banner", "-encoders"});
    if (!encoders.succeeded()) {
        if (error) {
            *error = text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "ffmpeg (%1) does not run."),
                io::utf8FromPath(ffmpeg));
        }
        return tools;
    }
    if (encoders.output.find(encoderOf(codec)) == std::string::npos) {
        if (error) {
            *error = text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                     "This ffmpeg (%1) has no %2, the encoder "
                                                     "the conversion needs."),
                                   io::utf8FromPath(ffmpeg), encoderOf(codec));
        }
        return tools;
    }

    tools.probe = [ffprobe](const fs::path& file) -> std::optional<PupMediaInfo> {
        const io::ProcessResult result = io::runProcess(
            ffprobe, {"-v", "error", "-show_entries",
                      "stream=codec_type,codec_name,profile,level,width,height,pix_fmt,"
                      "avg_frame_rate,"
                      "r_frame_rate:stream_disposition=attached_pic:stream_tags=alpha_mode",
                      "-of", "compact=p=0", io::utf8FromPath(file)});
        if (!result.succeeded()) {
            return std::nullopt;
        }
        return parsePupProbe(result.output);
    };
    tools.encode = [ffmpeg](const std::vector<std::string>& arguments, std::string* message) {
        const io::ProcessResult result = io::runProcess(ffmpeg, arguments);
        if (!result.succeeded() && message) {
            *message = result.started ? trim(result.output) : std::string("ffmpeg did not start");
        }
        return result.succeeded();
    };
    return tools;
}

PupPack readPupPackFolder(const fs::path& folder)
{
    std::vector<model::Asset> assets;
    std::error_code error;
    for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end;
         it.increment(error)) {
        if (!it->is_regular_file(error)) {
            continue;
        }
        const std::string relative = io::utf8FromPath(fs::relative(it->path(), folder, error));
        // The converter's own files in a pack converted before.
        if (relative == kManifest || relative.ends_with(kPartSuffix)) {
            continue;
        }
        model::Asset asset;
        asset.path = relative;
        asset.sourceFile = it->path();
        assets.push_back(std::move(asset));
    }
    return readPupPack(assets, "");
}

std::string writePupScreensIni(const PupLayout& layout)
{
    std::ostringstream out;
    out << "# The windows of the machine this PUP pack was converted for (ppuc-config\n"
           "# pup-convert). ppuc-dmd places PUP's windows by it.\n"
           "# The videos: hevc for a Raspberry Pi 4 or 5, h264 for a Pi 3 or Zero 2 W.\n"
           "[Video]\nCodec="
        << pupCodecName(layout.codec) << "\n\n";
    bool first = true;
    for (const PupWindow window : pupWindows()) {
        const PupMonitor& monitor = layout.monitor(window);
        out << (first ? "" : "\n") << '[' << pupWindowName(window) << "]\n";
        first = false;
        out << "Shown=" << (monitor.shown ? 1 : 0) << '\n';
        if (monitor.shown) {
            out << "Width=" << monitor.width << "\nHeight=" << monitor.height << '\n';
        }
        if (monitor.overlay) {
            out << "Overlay=" << (monitor.overlay->empty() ? "none" : *monitor.overlay) << '\n';
        }
    }
    return out.str();
}

std::optional<PupLayout> parsePupScreensIni(const std::string& text)
{
    PupLayout layout;
    PupMonitor* section = nullptr;
    bool video = false;
    bool any = false;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = nullptr;
            const std::string name = trim(line.substr(1, line.size() - 2));
            video = sameNameIgnoringCase(name, "Video");
            for (const PupWindow window : pupWindows()) {
                if (sameNameIgnoringCase(name, pupWindowName(window))) {
                    section = &layout.monitor(window);
                    any = true;
                }
            }
            continue;
        }
        const std::size_t equals = line.find('=');
        if ((!section && !video) || equals == std::string::npos) {
            continue;
        }
        const std::string key = lower(trim(line.substr(0, equals)));
        if (video) {
            if (key == "codec") {
                layout.codec = parsePupCodec(line.substr(equals + 1)).value_or(PupCodec::Hevc);
            }
            continue;
        }
        const long value = number(line.substr(equals + 1), 0);
        if (key == "shown") {
            section->shown = value != 0;
        } else if (key == "width") {
            section->width = static_cast<int>(value);
        } else if (key == "height") {
            section->height = static_cast<int>(value);
        } else if (key == "overlay") {
            const std::string file = trim(line.substr(equals + 1));
            section->overlay = lower(file) == "none" ? std::string() : file;
        }
    }
    if (!any) {
        return std::nullopt;
    }
    return layout;
}

std::string describePupVideo(const PupMediaInfo& info)
{
    if (!info.video) {
        return {};
    }
    std::string codec = info.codec;
    if (codec == "h264") {
        codec = "H.264";
    } else {
        std::transform(codec.begin(), codec.end(), codec.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    }
    return codec + ' ' + std::to_string(info.width) + 'x' + std::to_string(info.height);
}

std::string describePupVideo(PupCodec codec, int width, int height)
{
    PupMediaInfo info;
    info.video = true;
    info.codec = codec == PupCodec::H264 ? "h264" : "hevc";
    info.width = width;
    info.height = height;
    return describePupVideo(info);
}

std::optional<PupMonitor> parsePupMonitor(const std::string& text)
{
    const std::string value = lower(trim(text));
    if (value == "off") {
        return PupMonitor{};
    }
    const std::size_t x = value.find('x');
    if (x == std::string::npos) {
        return std::nullopt;
    }
    const long width = number(value.substr(0, x), 0);
    const long height = number(value.substr(x + 1), 0);
    if (width < 16 || height < 16 || width > 8192 || height > 8192) {
        return std::nullopt;
    }
    PupMonitor monitor;
    monitor.shown = true;
    monitor.width = static_cast<int>(width);
    monitor.height = static_cast<int>(height);
    return monitor;
}

namespace {

// Where a file of the pack comes from: its bytes copied out, a path ffmpeg can read, and what
// tells a changed source (for the manifest).
struct PupSource {
    std::string stamp;
    std::function<bool(const fs::path&)> copyTo;
    // A readable file; `temporary` when it was made for this and goes again after use.
    std::function<std::optional<fs::path>(bool* temporary)> path;
    // The source itself when it is a file on disk, readable without unpacking it.
    fs::path file;
};

std::string fileStamp(const fs::path& file)
{
    std::error_code error;
    const auto size = fs::file_size(file, error);
    // The clock's count is a 128-bit integer on some platforms, which streams do not print.
    const auto time =
        static_cast<long long>(fs::last_write_time(file, error).time_since_epoch().count());
    return std::to_string(size) + ' ' + std::to_string(time);
}

std::uintmax_t sizeOnDisk(const fs::path& file)
{
    std::error_code error;
    const std::uintmax_t size = fs::file_size(file, error);
    return error ? 0 : size;
}

std::string planStamp(const PupFilePlan& plan, PupCodec codec)
{
    std::ostringstream key;
    key << static_cast<int>(plan.action) << ' ' << plan.width << 'x' << plan.height << ' '
        << pupProfileVersion(codec);
    if (plan.fit != PupFit::Stretch) {
        key << (plan.fit == PupFit::Fill ? " fill" : " fit");
    }
    return key.str();
}

PupConvertReport convertPupFiles(const PupPack& pack,
                                 const std::function<PupSource(const std::string&)>& sourceOf,
                                 const fs::path& to, const PupLayout& layout,
                                 const PupMediaTools& tools,
                                 const std::function<void(const PupConvertProgress&)>& progress,
                                 const std::atomic<bool>* cancel)
{
    PupConvertReport report;
    std::error_code error;
    const bool canConvert = tools.probe && tools.encode;
    if (!canConvert) {
        report.notes.push_back(text::message(QT_TRANSLATE_NOOP(
            "ppucconfig::core",
            "There is no ffmpeg with %1: the PUP pack's videos are copied as they are, "
            "and the Pi decodes those it cannot in software."), encoderOf(layout.codec)));
    }
    const PupConversionPlan plan = planPupConversion(pack, layout);
    fs::create_directories(to, error);
    const std::map<std::string, std::string> previous = readManifest(to);
    std::map<std::string, std::string> manifest;

    std::size_t total = 0;
    for (const PupFilePlan& item : plan.files) {
        total += item.action == PupFileAction::LeaveOut ? 0 : 1;
    }
    PupConvertProgress state;
    state.total = total;

    const std::string screensFile = lower(fs::path(pack.screens.path).filename().string());
    for (const PupFilePlan& item : plan.files) {
        if (item.action == PupFileAction::LeaveOut) {
            report.leftOut.push_back(item.file);
            continue;
        }
        if (cancel && cancel->load()) {
            report.cancelled = true;
            break;
        }
        state.file = item.file;
        if (progress) {
            progress(state);
        }
        const fs::path out = to / io::pathFromUtf8(item.file);
        const auto finished = [&](PupFileState result, const std::optional<PupMediaInfo>& source,
                                  std::uintmax_t sourceBytes, const std::string& message = {}) {
            ++state.done;
            if (!progress) {
                return;
            }
            PupConvertProgress outcome = state;
            outcome.state = result;
            outcome.source = source;
            outcome.sourceBytes = sourceBytes;
            outcome.message = message;
            outcome.resultBytes = result == PupFileState::Failed ? 0 : sizeOnDisk(out);
            progress(outcome);
        };

        // screens.pup with the screens the machine does not show switched off.
        if (lower(item.file) == screensFile) {
            if (writeFile(out, io::writeCsv(plan.screens.csv))) {
                ++report.copied;
            } else {
                report.failed.emplace_back(item.file, "cannot write");
            }
            ++state.done;
            continue;
        }
        const PupSource source = sourceOf(item.file);
        // Without ffmpeg a video is copied, and the manifest says so: converting later does it.
        PupFilePlan done = item;
        if (!canConvert && done.action == PupFileAction::Convert) {
            done.action = PupFileAction::Copy;
            done.width = 0;
            done.height = 0;
        }
        const std::string key = source.stamp + ' ' + planStamp(done, layout.codec);
        if (const auto found = previous.find(item.file);
            found != previous.end() && found->second == key && fs::exists(out, error)) {
            manifest[item.file] = key;
            ++report.unchanged;
            // Only where it costs a look at a file, not unpacking one.
            const bool look = progress && canConvert && isPupVideo(item.file) &&
                              !source.file.empty();
            finished(PupFileState::Unchanged,
                     look ? tools.probe(source.file) : std::optional<PupMediaInfo>(),
                     look ? sizeOnDisk(source.file) : 0);
            continue;
        }
        fs::create_directories(out.parent_path(), error);

        bool copy = done.action == PupFileAction::Copy;
        std::optional<PupMediaInfo> info;
        std::uintmax_t sourceBytes = 0;
        if (done.action == PupFileAction::Convert) {
            bool temporary = false;
            const std::optional<fs::path> in = source.path(&temporary);
            if (in) {
                info = tools.probe(*in);
                sourceBytes = sizeOnDisk(*in);
            }
            const auto release = [&] {
                if (temporary && in) {
                    std::error_code removed;
                    fs::remove(*in, removed);
                }
            };
            if (!info || !info->video) {
                release();
                report.failed.emplace_back(item.file, in ? "no video stream found"
                                                         : "cannot read the source");
                finished(PupFileState::Failed, info, sourceBytes, report.failed.back().second);
                continue;
            }
            if (info->alpha) {
                report.alpha.push_back(item.file);
                copy = true;
            } else if (pupVideoConforms(*info, item.width, item.height, layout.codec)) {
                copy = true;
            } else {
                fs::path part = out;
                part += kPartSuffix;
                std::string message;
                const bool encoded = tools.encode(
                    pupEncodeArguments(*in, part, item.width, item.height, *info, item.fit,
                                       layout.codec),
                    &message);
                release();
                std::error_code moved;
                if (encoded) {
                    fs::rename(part, out, moved);
                    if (moved) {
                        // Windows does not rename onto an existing file.
                        moved.clear();
                        fs::remove(out, moved);
                        fs::rename(part, out, moved);
                    }
                }
                if (encoded && !moved) {
                    manifest[item.file] = key;
                    ++report.converted;
                    finished(PupFileState::Converted, info, sourceBytes);
                } else {
                    fs::remove(part, moved);
                    report.failed.emplace_back(item.file, message.empty() ? "ffmpeg failed"
                                                                          : message);
                    finished(PupFileState::Failed, info, sourceBytes,
                             report.failed.back().second);
                }
                continue;
            }
            release();
        }
        if (copy) {
            if (source.copyTo(out)) {
                manifest[item.file] = key;
                ++report.copied;
                finished(PupFileState::Copied, info, sourceBytes);
            } else {
                report.failed.emplace_back(item.file, "cannot copy");
                finished(PupFileState::Failed, info, sourceBytes, report.failed.back().second);
            }
        }
    }

    // What an earlier run wrote and this layout no longer has.
    if (!report.cancelled) {
        std::set<std::string> kept;
        for (const PupFilePlan& item : plan.files) {
            if (item.action != PupFileAction::LeaveOut) {
                kept.insert(item.file);
            }
        }
        for (const auto& [file, key] : previous) {
            if (!kept.count(file)) {
                fs::remove(to / io::pathFromUtf8(file), error);
            }
        }
    } else {
        // Keep what an earlier run made and this one did not get to.
        for (const auto& [file, key] : previous) {
            manifest.emplace(file, key);
        }
    }
    writeManifest(to, manifest);
    writeFile(to / kPupScreensIni, writePupScreensIni(layout));
    state.file.clear();
    if (progress) {
        progress(state);
    }
    return report;
}

} // namespace

PupConvertReport convertPupPack(const fs::path& source, const fs::path& target,
                                const PupLayout& layout, const PupMediaTools& tools,
                                const std::function<void(const PupConvertProgress&)>& progress,
                                const std::atomic<bool>* cancel)
{
    PupConvertReport report;
    std::error_code error;
    const fs::path from = fs::weakly_canonical(source, error);
    const fs::path to = fs::weakly_canonical(target, error);
    if (!fs::is_directory(from, error)) {
        report.notes.push_back(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "The PUP pack %1 is not a folder."),
            io::utf8FromPath(source)));
        return report;
    }
    if (std::mismatch(from.begin(), from.end(), to.begin(), to.end()).first == from.end()) {
        report.notes.push_back(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core",
                              "The converted pack cannot go into the pack itself (%1)."),
            io::utf8FromPath(target)));
        return report;
    }
    if (!tools.probe || !tools.encode) {
        report.notes.push_back(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "There is no ffmpeg to convert with.")));
        return report;
    }
    const auto sourceOf = [&from](const std::string& file) {
        const fs::path path = from / io::pathFromUtf8(file);
        PupSource result;
        result.stamp = fileStamp(path);
        result.file = path;
        result.copyTo = [path](const fs::path& out) {
            std::error_code copied;
            fs::copy_file(path, out, fs::copy_options::overwrite_existing, copied);
            return !copied;
        };
        result.path = [path](bool* temporary) -> std::optional<fs::path> {
            *temporary = false;
            return path;
        };
        return result;
    };
    return convertPupFiles(readPupPackFolder(from), sourceOf, to, layout, tools, progress,
                           cancel);
}

PupConvertReport convertPupPackAssets(const std::vector<model::Asset>& packAssets,
                                      const std::string& folder, const fs::path& target,
                                      const PupLayout& layout, const PupMediaTools& tools,
                                      const std::function<void(const PupConvertProgress&)>& progress,
                                      const std::atomic<bool>* cancel)
{
    const std::vector<model::Asset> assets = applyPupOverlays(packAssets, folder, layout);
    std::map<std::string, const model::Asset*> byFile;
    for (const model::Asset& asset : assets) {
        if (asset.path.size() > folder.size() && asset.path.rfind(folder, 0) == 0) {
            byFile[asset.path.substr(folder.size())] = &asset;
        }
    }
    const auto sourceOf = [&byFile, &target](const std::string& file) {
        PupSource result;
        const auto found = byFile.find(file);
        if (found == byFile.end()) {
            result.copyTo = [](const fs::path&) { return false; };
            result.path = [](bool*) -> std::optional<fs::path> { return std::nullopt; };
            return result;
        }
        const model::Asset& asset = *found->second;
        if (asset.bytes) {
            result.stamp = "bytes " + std::to_string(asset.bytes->size()) + ' ' +
                           std::to_string(std::hash<std::string>{}(*asset.bytes));
        } else if (!asset.sourceZip.empty()) {
            result.stamp = fileStamp(asset.sourceZip) + ' ' + asset.sourceEntry;
        } else {
            result.stamp = fileStamp(asset.sourceFile);
            result.file = asset.sourceFile;
        }
        result.copyTo = [&asset](const fs::path& out) {
            return project::copyAssetFile(asset, out);
        };
        result.path = [&asset, &target, file](bool* temporary) -> std::optional<fs::path> {
            *temporary = false;
            if (!asset.bytes && asset.sourceZip.empty()) {
                return asset.sourceFile;
            }
            // In a zip or in memory: unpacked beside where it goes, for ffmpeg to read.
            fs::path unpacked = target / io::pathFromUtf8(file);
            unpacked += ".ppuc-source";
            if (!project::copyAssetFile(asset, unpacked)) {
                return std::nullopt;
            }
            *temporary = true;
            return unpacked;
        };
        return result;
    };
    return convertPupFiles(readPupPack(assets, folder), sourceOf, target, layout, tools,
                           progress, cancel);
}

std::optional<PupLayout> machinePupLayout(const model::Game& game)
{
    const value::Value* monitors = game.game().fields.find("monitors");
    if (!monitors || !monitors->isList()) {
        return std::nullopt;
    }
    PupLayout layout;
    layout.codec =
        parsePupCodec(model::textField(game.game().fields, "pupCodec")).value_or(PupCodec::Hevc);
    bool any = false;
    for (const value::Value& monitor : monitors->items()) {
        const std::string window = model::textField(monitor, "pup");
        for (const PupWindow candidate : pupWindows()) {
            if (!sameNameIgnoringCase(window, pupWindowName(candidate))) {
                continue;
            }
            PupMonitor& target = layout.monitor(candidate);
            target.width = static_cast<int>(model::intField(monitor, "width"));
            target.height = static_cast<int>(model::intField(monitor, "height"));
            target.shown = target.width > 0 && target.height > 0;
            any = true;
        }
    }
    if (!any) {
        return std::nullopt;
    }
    return layout;
}

} // namespace ppucconfig::runtime
