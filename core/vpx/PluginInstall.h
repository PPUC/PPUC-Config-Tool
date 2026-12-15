#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ppucconfig::vpx {

// Installs PPUC's plugin for Visual Pinball X into VPX's settings folder, as the installer
// scripts in ppuc's plugin zip do (ppuc: src/vpxplugin/install/).
//
// VPX loads plugins from its own folder and from plugins/ in its settings folder. Its own folder
// is the signed .app on macOS, which a plugin put into would break, so the plugin goes into the
// settings folder: <settings>/plugins/ppuc, switched on in <settings>/VPinballX.ini.

// The plugin sections switched on: PPUC's, and VPX's own PUP and AltSound, which PPUC games use.
[[nodiscard]] const std::vector<std::string>& pluginSections();

// Where VPX keeps its settings folders, one per minor version (SDL's pref path for
// "VPinballX"): ~/Library/Application Support/VPinballX on macOS, %APPDATA%\VPinballX on
// Windows, $XDG_DATA_HOME/VPinballX or ~/.local/share/VPinballX elsewhere.
[[nodiscard]] std::filesystem::path settingsBase();

// The newest version folder (10.9 before 10.8) in `base`. Nothing when VPX has not been started
// yet: VPX makes the folder on its first start and does more then, so it is not made here.
[[nodiscard]] std::optional<std::filesystem::path> newestSettingsFolder(
    const std::filesystem::path& base);

// The oldest VPX the plugin runs in, as ppuc's installers have it: the plugin uses VPX's SDL
// and plugin API at the revision ppuc builds against.
inline constexpr std::pair<int, int> kMinimumVpx{10, 9};

// The version a settings folder is for, from its name ("10.9"); nothing for another name.
[[nodiscard]] std::optional<std::pair<int, int>> settingsVersion(
    const std::filesystem::path& folder);

// VPinballX.ini with "Enable = 1" in each of the sections, a section appended where it is
// missing. Everything else is kept as it is, comments and line endings included.
[[nodiscard]] std::string enablePlugins(const std::string& ini,
                                        const std::vector<std::string>& sections);

// A setting of VPinballX.ini or a table's <Table>.ini.
struct IniSetting {
    std::string section;
    std::string key;
    std::string value;
};

// PPUC's scoreboard drawn before PUP's and B2S's renderers on VPX's Backglass and ScoreView
// windows: Priority.PPUC_Scoreboard = 100, VPX's highest. VPX gives every renderer 0 until it is
// set and keeps, for a tie, the order it found the plugins' folders in, so PUP's can take the
// window and show its scene without the scoreboard (ppuc's docs/VPX_PLUGIN.md).
[[nodiscard]] const std::vector<IniSetting>& scoreboardPriorities();

// `ini` with each setting set in its section, the section appended where it is missing; with
// `keepSet`, a key that already has a value keeps it (an author's own choice). Everything else
// is kept as it is, comments and line endings included.
[[nodiscard]] std::string setIniValues(const std::string& ini,
                                       const std::vector<IniSetting>& settings, bool keepSet);

// Whether Visual Pinball X is running. It writes its VPinballX.ini when it quits, over the
// plugins switched on here, so installing waits until it is not.
[[nodiscard]] bool vpxIsRunning();

struct InstallResult {
    bool ok = false;
    std::string error;
    std::filesystem::path pluginFolder; // <settings>/plugins/ppuc
    std::filesystem::path ini;          // <settings>/VPinballX.ini
    std::filesystem::path backup;       // the INI as it was, when there was one
};

// Installs the plugin from `source` into the settings folder `settings`:
//   - a zip of ppuc's release (ppuc/plugin.cfg in it),
//   - a folder with a ppuc folder in it (the unpacked zip, or vpx-plugins/ of a ppuc package),
//   - the ppuc folder itself, or its plugin.cfg.
// Replaces an installed plugin, takes the quarantine off the files on macOS and switches the
// plugins on, keeping the INI as VPinballX.ini.bak first.
[[nodiscard]] InstallResult installPlugin(const std::filesystem::path& source,
                                          const std::filesystem::path& settings);

} // namespace ppucconfig::vpx
