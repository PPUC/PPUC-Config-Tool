#include "model/IniPages.h"

#include <algorithm>

#include "model/IniKeys.h"

namespace ppucconfig::model {

using value::Value;

namespace {

bool truthy(const Value* value)
{
    return value && value->isScalar() && (value->text() == "1" || value->text() == "true");
}

} // namespace

bool isObsoleteIniKey(std::string_view section, std::string_view key)
{
    if (section == "Paths") {
        return key == "ConfigFile" || key == "Rom" || key == "Serial" || key == "PinmamePath" ||
               key == "Rules" || key == "MusicFiles" || key == "Translite" ||
               key == "TransliteAttract";
    }
    return section == "Runtime" && (key == "AltSoundFolder" || key == "PUPFolder");
}

std::string_view iniPage(std::string_view section, std::string_view key)
{
    if (section == "Game") {
        return "";
    }
    if (section == "Menu") {
        return "menu";
    }
    if (section == "Attract") {
        return "attract";
    }
    if (section == "Audio") {
        return key == "RomVolume" ? "packs" : "sound";
    }
    if (section == "Speech") {
        return "sound";
    }
    if (section == "Paths") {
        if (key == "MusicFiles" || key == "MusicGapMs") {
            return "sound";
        }
        if (key == "Translite" || key == "TransliteAttract") {
            return "display:Translite";
        }
        if (key == "Rom" || key == "PinmamePath" || key == "Rules") {
            return "packs";
        }
        return "operation";
    }
    // Each display is a page of its own below Displays ("display:ZeDMD"), shown in the tree
    // when the machine has it (displayPages()).
    if (section == "ZeDMD") {
        return "display:ZeDMD";
    }
    if (section == "ZeDMD-WiFi") {
        return "display:ZeDMD-WiFi";
    }
    if (section == "ZeDMD-SPI") {
        return "display:ZeDMD-SPI";
    }
    if (section == "Pixelcade") {
        return "display:Pixelcade";
    }
    if (section == "PIN2DMD") {
        return "display:PIN2DMD";
    }
    if (section == "PinDMD3") {
        return "display:PinDMD3";
    }
    // A variant's: how the game uses the backbox screen.
    if (section == "VirtualDMD") {
        return "display";
    }
    if (section == "Translite") {
        return "display:Translite";
    }
    if (section == "OutputFilters" || section == "Backbox") {
        return "display";
    }
    if (section == "Runtime") {
        static const std::vector<std::string_view> packs = {
            "Rules", "AltColor", "SerumTimeout", "SerumSkipFrames", "SerumResolution", "PUP",
            "AltSound", "AltSoundMode", "AltSoundFolder", "PUPFolder", "B2S",
            "B2SSegmentAngleDegrees", "B2SSegmentGlow", "B2SSegmentSmoothing", "NvramSave"};
        if (std::find(packs.begin(), packs.end(), key) != packs.end()) {
            return "packs";
        }
        if (key == "ConsoleDisplay" || key == "DumpDisplay") {
            return "display";
        }
        if (key == "NoSound") {
            return "sound";
        }
        return "operation";
    }
    // BenchTest, and a section the tool does not know.
    return "operation";
}

const std::vector<std::string_view>& dmdSections()
{
    static const std::vector<std::string_view> sections = {
        "ZeDMD", "ZeDMD-WiFi", "ZeDMD-SPI", "Pixelcade", "PIN2DMD", "PinDMD3", "VirtualDMD"};
    return sections;
}

std::vector<std::string> displayPages()
{
    std::vector<std::string> pages;
    for (const std::string_view section : dmdSections()) {
        // The virtual DMD is not hardware: a game's use of the backbox screen.
        if (section != "VirtualDMD") {
            pages.push_back("display:" + std::string(section));
        }
    }
    pages.push_back("display:Translite");
    return pages;
}

bool dmdActive(const Value* ini, std::string_view section)
{
    const Value* entries = ini && ini->isMap() ? ini->find(section) : nullptr;
    const Value* enabled = entries && entries->isMap() ? entries->find("Enabled") : nullptr;
    if (enabled && enabled->isScalar() && !enabled->text().empty()) {
        return truthy(enabled);
    }
    for (const IniKey& key : iniKeys()) {
        if (key.section == section && key.key == "Enabled") {
            return key.example == "1" || key.example == "true";
        }
    }
    return false;
}

std::string dmdEnabledText(std::string_view section, bool active)
{
    if (section == "VirtualDMD") {
        return active ? "true" : "false";
    }
    return active ? "1" : "0";
}

} // namespace ppucconfig::model
