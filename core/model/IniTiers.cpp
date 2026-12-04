#include "model/IniTiers.h"

#include <algorithm>
#include <vector>

namespace ppucconfig::model {

namespace {

struct TierEntry {
    std::string_view section;
    std::string_view key;
    IniTier tier;
};

constexpr IniTier I = IniTier::Important;
constexpr IniTier O = IniTier::Optional;
constexpr IniTier E = IniTier::Expert;
constexpr IniTier A = IniTier::Automatic;
constexpr IniTier R = IniTier::RunTime;

const std::vector<TierEntry>& tiers()
{
    static const std::vector<TierEntry> entries = {
        {"Game", "Rom", I},
        {"Game", "Engine", I},
        {"Game", "AltSoundHardware", O},
        // The game folder implies them; Rom and Rules here are the older spellings.
        {"Paths", "ConfigFile", E},
        {"Paths", "Rom", E},
        {"Paths", "Serial", O},
        {"Paths", "PinmamePath", E},
        {"Paths", "Rules", E},
        {"Paths", "MusicFiles", O},
        {"Paths", "MusicGapMs", O},
        {"Paths", "Translite", E},
        {"Paths", "TransliteAttract", E},
        {"Audio", "Volume", O},
        {"Audio", "RomVolume", O},
        {"Audio", "SpeechVolume", O},
        {"Audio", "MusicVolume", O},
        {"Audio", "MusicDuckPercent", O},
        {"Audio", "SongSelect", O},
        {"Attract", "Slides", O},
        {"Attract", "SlidesIdleMs", O},
        {"Attract", "SlideDurationMs", O},
        {"Attract", "SlideNextSwitch", O},
        {"Attract", "SlidePreviousSwitch", O},
        {"Attract", "SlideBorderPercent", E},
        {"Attract", "SlideOpacityPercent", E},
        {"Attract", "SlideFadeMs", E},
        {"Menu", "Title", I},
        {"Menu", "Info", O},
        {"Menu", "Image", O},
        {"Menu", "SelectedImage", O},
        {"Menu", "Order", O},
        {"Menu", "Hidden", O},
        {"Menu", "Arguments", E},
        {"Menu", "LeftFlipperSwitch", E},
        {"Menu", "RightFlipperSwitch", E},
        {"Menu", "StartSwitch", E},
        {"Backbox", "Address", E},
        {"Backbox", "Port", E},
        {"Runtime", "NoSerial", R},
        {"Runtime", "NoDisplay", R},
        {"Runtime", "NoSound", R},
        {"Runtime", "NoTimeFence", R},
        {"Runtime", "Debug", R},
        {"Runtime", "DebugErrors", R},
        {"Runtime", "DebugSwitches", R},
        {"Runtime", "DebugCoils", R},
        {"Runtime", "DebugLamps", R},
        {"Runtime", "DebugEffects", R},
        {"Runtime", "DebugSoundCommands", R},
        {"Runtime", "DebugAudio", R},
        {"Runtime", "DebugSegments", R},
        {"Runtime", "SwitchMonitor", R},
        // The packs and the rules: derived from what the project holds (runtime::derivedIniKeys).
        {"Runtime", "Rules", A},
        {"Runtime", "AltColor", A},
        {"Runtime", "SerumTimeout", E},
        {"Runtime", "SerumSkipFrames", E},
        {"Runtime", "SerumResolution", E},
        {"Runtime", "PUP", A},
        {"Runtime", "AltSound", A},
        {"Runtime", "AltSoundMode", O},
        {"Runtime", "AltSoundFolder", E},
        {"Runtime", "PUPFolder", E},
        {"Runtime", "PluginDir", E},
        {"Runtime", "B2S", A},
        {"Runtime", "B2SSegmentAngleDegrees", E},
        {"Runtime", "B2SSegmentGlow", E},
        {"Runtime", "B2SSegmentSmoothing", E},
        {"Runtime", "ConsoleDisplay", R},
        {"Runtime", "DumpDisplay", R},
        {"Runtime", "SkipBoards", R},
        {"Runtime", "FirmwarePath", E},
        {"Runtime", "AllowFirmwareUpdate", E},
        {"Runtime", "AllowUnvalidatedFirmwareUpdate", E},
        {"Runtime", "AllowFirmwareDowngrade", E},
        {"Runtime", "AllowDevFirmwareUpdate", E},
        {"Runtime", "SwitchReplyDelayUs", O},
        {"Runtime", "SwitchIdleRefreshPolls", E},
        {"Runtime", "SwitchRefreshIdleMs", E},
        {"Runtime", "SwitchMinHoldMs", E},
        {"Runtime", "OutputFrameIntervalMs", E},
        {"Runtime", "BallSearch", O},
        {"Runtime", "BallSearchDelayMs", E},
        {"Runtime", "BallSearchRoundDelayMs", E},
        {"Runtime", "BallTroughSwitch", O},
        {"Runtime", "BallTroughGraceMs", E},
        {"Runtime", "CoilHoldFrames", E},
        {"Runtime", "CloseCoinDoor", O},
        {"Runtime", "CoinDoorButtons", O},
        {"Runtime", "ToolSounds", O},
        {"Runtime", "HardReset", E},
        {"Runtime", "NvramSave", O},
        {"Runtime", "HealthSnapshots", E},
        {"Runtime", "HealthErrorsPerMinute", E},
        {"OutputFilters", "RoundedCorners", O},
        // The displays: the hardware of the machine. Which one is there matters; how it is
        // reached is detected unless set.
        {"ZeDMD", "Enabled", I},
        {"ZeDMD", "Device", O},
        {"ZeDMD", "Debug", R},
        {"ZeDMD", "Brightness", O},
        {"ZeDMD-WiFi", "Enabled", I},
        {"ZeDMD-WiFi", "WiFiAddr", I},
        {"ZeDMD-SPI", "Enabled", I},
        {"ZeDMD-SPI", "Speed", E},
        {"ZeDMD-SPI", "FramePause", E},
        {"ZeDMD-SPI", "Width", O},
        {"ZeDMD-SPI", "Height", O},
        {"Pixelcade", "Enabled", I},
        {"Pixelcade", "Device", O},
        {"PIN2DMD", "Enabled", I},
        {"PinDMD3", "Enabled", I},
        {"PinDMD3", "Device", O},
        {"Speech", "Enabled", O},
        {"Speech", "Greeting", R},
        {"Speech", "Backend", E},
        {"Speech", "Voice", O},
        {"Speech", "Rate", E},
        {"Speech", "Pitch", E},
        {"BenchTest", "SwitchTest", R},
        {"BenchTest", "CoilTest", R},
        {"BenchTest", "LampTest", R},
        {"BenchTest", "GITest", R},
        {"BenchTest", "FlasherTest", R},
        {"BenchTest", "LedStringTest", R},
        {"BenchTest", "Interactive", R},
        {"BenchTest", "Number", R},
        {"Translite", "Window", E},
        {"Translite", "Width", E},
        {"Translite", "Height", E},
        {"Translite", "Screen", O},
        {"VirtualDMD", "Enabled", I},
        {"VirtualDMD", "HD", O},
        {"VirtualDMD", "Window", E},
        {"VirtualDMD", "Width", O},
        {"VirtualDMD", "Height", O},
        {"VirtualDMD", "Screen", O},
        {"VirtualDMD", "X", E},
        {"VirtualDMD", "Y", E},
        {"VirtualDMD", "Rotation", O},
        {"VirtualDMD", "Renderer", O},
    };
    return entries;
}

const TierEntry* findTier(std::string_view section, std::string_view key)
{
    const auto& entries = tiers();
    const auto it = std::find_if(entries.begin(), entries.end(), [&](const TierEntry& entry) {
        return entry.section == section && entry.key == key;
    });
    return it == entries.end() ? nullptr : &*it;
}

} // namespace

IniTier iniTier(std::string_view section, std::string_view key)
{
    const TierEntry* entry = findTier(section, key);
    return entry ? entry->tier : IniTier::Expert;
}

bool hasIniTier(std::string_view section, std::string_view key)
{
    return findTier(section, key) != nullptr;
}

} // namespace ppucconfig::model
