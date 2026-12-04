#include "model/IniPages.h"

#include <algorithm>

namespace ppucconfig::model {

using value::Value;

namespace {

bool truthy(const Value* value)
{
    return value && value->isScalar() && (value->text() == "1" || value->text() == "true");
}

} // namespace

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
    if (section == "VirtualDMD") {
        return "display:VirtualDMD";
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

std::vector<std::string> displayPages(const Value* ini, bool all)
{
    std::vector<std::string> pages;
    const std::string chosen = chosenDmd(ini);
    for (const std::string_view section : dmdSections()) {
        const Value* entries = ini && ini->isMap() ? ini->find(section) : nullptr;
        const bool enabled =
            truthy(entries && entries->isMap() ? entries->find("Enabled") : nullptr);
        if (all || std::string(section) == chosen || (chosen == "*" && enabled)) {
            pages.push_back("display:" + std::string(section));
        }
    }
    pages.push_back("display:Translite");
    return pages;
}

std::string chosenDmd(const Value* ini)
{
    std::string chosen;
    for (const std::string_view section : dmdSections()) {
        const Value* entries = ini && ini->isMap() ? ini->find(section) : nullptr;
        if (truthy(entries && entries->isMap() ? entries->find("Enabled") : nullptr)) {
            if (!chosen.empty()) {
                return "*";
            }
            chosen = std::string(section);
        }
    }
    return chosen;
}

Value withDmd(const Value* ini, std::string_view section)
{
    Value result = ini && ini->isMap() ? *ini : Value::map();
    for (const std::string_view dmd : dmdSections()) {
        const std::string name(dmd);
        Value entries = result.find(name) && result.find(name)->isMap() ? *result.find(name)
                                                                         : Value::map();
        if (section.empty()) {
            entries.remove("Enabled");
        } else {
            // libdmdutil's sections switch with 1 and 0, ppuc's virtual DMD with true and false.
            const bool on = dmd == section;
            entries.set("Enabled", Value::string(dmd == "VirtualDMD" ? (on ? "true" : "false")
                                                                     : (on ? "1" : "0")));
        }
        if (entries.members().empty()) {
            result.remove(name);
        } else {
            result.set(name, std::move(entries));
        }
    }
    return result;
}

} // namespace ppucconfig::model
