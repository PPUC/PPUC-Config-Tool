#include "runtime/PupOverlay.h"

#include <algorithm>
#include <cstdint>
#include <memory>

#include "project/ProjectFile.h"

namespace ppucconfig::runtime {

namespace {

constexpr const char* kOverlayFolder = "PuPOverlays";
constexpr const char* kStartTrigger = "D0";

std::string trim(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

bool endsWithIgnoringCase(const std::string& text, const std::string& ending)
{
    return text.size() >= ending.size() &&
           sameNameIgnoringCase(text.substr(text.size() - ending.size()), ending);
}

bool isOverlayFolder(const std::string& folder)
{
    return sameNameIgnoringCase(folder, kOverlayFolder) ||
           sameNameIgnoringCase(folder, "PuPAlphas");
}

// The window's own screen, "" when the layout does not show the window.
std::string rootScreen(const PupPack& pack, const PupLayout& layout, PupWindow window)
{
    for (const PupScreenPlacement& placement : placePupScreens(pack, layout)) {
        if (placement.window == window) {
            return placement.screen;
        }
    }
    return {};
}

// The lines of triggers.pup that lay an overlay over the screen at the start.
std::vector<std::size_t> startOverlays(const PupPack& pack, const std::string& screen)
{
    std::vector<std::size_t> lines;
    if (screen.empty()) {
        return lines;
    }
    for (const std::size_t index : pack.triggers.csv.rows()) {
        const io::CsvLine& line = pack.triggers.csv.lines[index];
        if (trim(line.field(kTriggerActive)) == "1" &&
            sameNameIgnoringCase(trim(line.field(kTriggerTrigger)), kStartTrigger) &&
            trim(line.field(kTriggerScreen)) == screen &&
            isOverlayFolder(trim(line.field(kTriggerPlaylist)))) {
            lines.push_back(index);
        }
    }
    return lines;
}

// The pack's own spelling of the file; empty when it has none.
std::string packFile(const PupPack& pack, const std::string& file)
{
    for (const std::string& candidate : pack.files) {
        if (sameNameIgnoringCase(candidate, file)) {
            return candidate;
        }
    }
    return {};
}

} // namespace

std::vector<std::string> pupOverlayImages(const PupPack& pack)
{
    std::vector<std::string> images;
    for (const std::string& file : pack.files) {
        const std::size_t slash = file.find('/');
        if (slash != std::string::npos && file.find('/', slash + 1) == std::string::npos &&
            isOverlayFolder(file.substr(0, slash)) && endsWithIgnoringCase(file, ".png")) {
            images.push_back(file);
        }
    }
    std::sort(images.begin(), images.end());
    return images;
}

std::string pupWindowOverlay(const PupPack& pack, const PupLayout& layout, PupWindow window)
{
    const std::vector<std::size_t> lines = startOverlays(pack, rootScreen(pack, layout, window));
    if (lines.empty()) {
        return {};
    }
    // The last one stays: they all set the same label.
    const io::CsvLine& line = pack.triggers.csv.lines[lines.back()];
    const std::string file = trim(line.field(kTriggerFile));
    return file.empty() ? std::string()
                        : packFile(pack, trim(line.field(kTriggerPlaylist)) + "/" + file);
}

bool pupOverlayGoes(const PupPack& pack, const PupLayout& layout, PupWindow window)
{
    if (layout.monitor(window).overlay || layout.fullscreen.empty()) {
        return false;
    }
    const std::vector<PupScreenPlacement> placements = placePupScreens(pack, layout);
    return std::any_of(placements.begin(), placements.end(),
                       [&](const PupScreenPlacement& placement) {
                           return placement.window == window && placement.fullscreen;
                       });
}

std::optional<PupOverlayInfo> readPupOverlayInfo(std::string_view bytes)
{
    static constexpr std::string_view kSignature("\x89PNG\r\n\x1a\n", 8);
    if (bytes.size() < 33 || bytes.substr(0, 8) != kSignature || bytes.substr(12, 4) != "IHDR") {
        return std::nullopt;
    }
    const auto number = [&](std::size_t at) {
        std::uint32_t value = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            value = (value << 8U) | static_cast<unsigned char>(bytes[at + i]);
        }
        return value;
    };
    const std::uint32_t width = number(16);
    const std::uint32_t height = number(20);
    if (width == 0 || height == 0 || width > 16384 || height > 16384) {
        return std::nullopt;
    }
    PupOverlayInfo info;
    info.width = static_cast<int>(width);
    info.height = static_cast<int>(height);
    // Colour types 4 and 6 have an alpha channel, the others may have a tRNS chunk before the
    // picture's data.
    const unsigned char colour = static_cast<unsigned char>(bytes[25]);
    info.transparency = colour == 4 || colour == 6;
    std::size_t at = 8;
    while (!info.transparency && at + 12 <= bytes.size()) {
        const std::string_view name = bytes.substr(at + 4, 4);
        if (name == "IDAT") {
            break;
        }
        info.transparency = name == "tRNS";
        at += 12U + static_cast<std::size_t>(number(at));
    }
    return info;
}

std::string addPupOverlay(std::vector<model::Asset>& assets, const std::string& folder,
                          const std::string& name, const std::string& bytes)
{
    // A name triggers.pup can hold, and only a name.
    std::string clean = trim(pupFieldText(name));
    if (const std::size_t slash = clean.find_last_of("/\\"); slash != std::string::npos) {
        clean = clean.substr(slash + 1);
    }
    std::string stem = endsWithIgnoringCase(clean, ".png") ? clean.substr(0, clean.size() - 4)
                                                           : clean;
    if (stem.empty()) {
        stem = "overlay";
    }
    std::string overlays = kOverlayFolder;
    for (const std::string& file : packFilesIn(assets, folder)) {
        const std::size_t slash = file.find('/');
        if (slash != std::string::npos &&
            sameNameIgnoringCase(file.substr(0, slash), kOverlayFolder)) {
            overlays = file.substr(0, slash);
            break;
        }
    }
    for (int copy = 1;; ++copy) {
        const std::string number = copy == 1 ? std::string() : "-" + std::to_string(copy);
        const std::string file = overlays + "/" + stem + number + ".png";
        const auto there = std::find_if(assets.begin(), assets.end(), [&](const auto& asset) {
            return sameNameIgnoringCase(asset.path, folder + file);
        });
        if (there == assets.end()) {
            model::Asset asset;
            asset.path = folder + file;
            asset.bytes = std::make_shared<const std::string>(bytes);
            assets.push_back(std::move(asset));
            return file;
        }
        if (project::readAsset(*there) == bytes) {
            return there->path.substr(folder.size());
        }
    }
}

std::vector<model::Asset> applyPupOverlays(std::vector<model::Asset> assets,
                                           const std::string& folder, const PupLayout& layout)
{
    PupPack pack = readPupPack(assets, folder);
    for (const PupWindow window : pupWindows()) {
        const PupMonitor& monitor = layout.monitor(window);
        if (!monitor.overlay && !pupOverlayGoes(pack, layout, window)) {
            continue;
        }
        const std::string screen = rootScreen(pack, layout, window);
        if (screen.empty()) {
            continue;
        }
        const std::string wanted = monitor.overlay.value_or("");
        const std::string file = wanted.empty() ? std::string() : packFile(pack, wanted);
        const std::size_t slash = file.find('/');
        if (!wanted.empty() &&
            (slash == std::string::npos || !isOverlayFolder(file.substr(0, slash)))) {
            continue;
        }
        std::vector<std::size_t> lines = startOverlays(pack, screen);
        if (!wanted.empty()) {
            const std::string playlist = file.substr(0, slash);
            const std::string name = file.substr(slash + 1);
            const std::vector<std::string> playlists = pupPlaylistFolders(pack);
            if (std::none_of(playlists.begin(), playlists.end(), [&](const std::string& known) {
                    return sameNameIgnoringCase(known, playlist);
                })) {
                addPupPlaylist(pack, playlist, screen);
            }
            if (lines.empty()) {
                const std::size_t added = addPupTrigger(pack, playlist, name);
                io::CsvLine& line = pack.triggers.csv.lines[added];
                line.set(kTriggerDescription, "Overlay");
                line.set(kTriggerTrigger, kStartTrigger);
                line.set(kTriggerScreen, screen);
            } else {
                io::CsvLine& line = pack.triggers.csv.lines[lines.back()];
                line.set(kTriggerPlaylist, playlist);
                line.set(kTriggerFile, name);
                lines.pop_back();
            }
        }
        for (const std::size_t index : lines) {
            pack.triggers.csv.lines[index].set(kTriggerActive, "0");
        }
    }
    for (model::Asset& changed : changedPupFiles(pack)) {
        const auto there = std::find_if(assets.begin(), assets.end(), [&](const auto& asset) {
            return sameNameIgnoringCase(asset.path, changed.path);
        });
        if (there == assets.end()) {
            assets.push_back(std::move(changed));
        } else {
            *there = std::move(changed);
        }
    }
    return assets;
}

} // namespace ppucconfig::runtime
