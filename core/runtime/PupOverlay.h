#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/PupConvert.h"

namespace ppucconfig::runtime {

// The picture a PUP pack lays over a window: a PNG with holes where the videos show. PUP draws
// what a trigger plays from the playlist "PuPOverlays" (or "PuPAlphas") as a label over the whole
// window and everything in it, and fires the trigger "D0" once at the start. A pack chooses its
// overlay with such a D0 trigger on the window's own screen, and often brings others, which
// people exchange by hand in triggers.pup.

// The pictures in the pack's overlay folders, relative to the pack's folder, sorted.
[[nodiscard]] std::vector<std::string> pupOverlayImages(const PupPack& pack);

// The overlay the pack lays over the window from the start, relative to the pack's folder; empty
// when it has none, or the layout does not show the window.
[[nodiscard]] std::string pupWindowOverlay(const PupPack& pack, const PupLayout& layout,
                                           PupWindow window);

// Whether the overlay of a window goes with the pack's frame: a main video is shown full screen
// in it, and the layout names no overlay.
[[nodiscard]] bool pupOverlayGoes(const PupPack& pack, const PupLayout& layout, PupWindow window);

// A PNG's size and whether it can have transparent places, from its header.
struct PupOverlayInfo {
    int width = 0;
    int height = 0;
    bool transparency = false;
};
// Nothing when the bytes are no PNG.
[[nodiscard]] std::optional<PupOverlayInfo> readPupOverlayInfo(std::string_view bytes);

// A picture of the user's own among the pack's overlays (`assets` below `folder`), under its
// name, or another one when the pack has a different picture of that name. Its path relative to
// the pack's folder, for PupMonitor::overlay.
[[nodiscard]] std::string addPupOverlay(std::vector<model::Asset>& assets,
                                        const std::string& folder, const std::string& name,
                                        const std::string& bytes);

// The pack with the overlays the layout names (PupMonitor::overlay) in its triggers.pup; an
// overlay the pack does not have changes nothing. convertPupPackAssets() does this itself.
[[nodiscard]] std::vector<model::Asset> applyPupOverlays(std::vector<model::Asset> assets,
                                                         const std::string& folder,
                                                         const PupLayout& layout);

} // namespace ppucconfig::runtime
