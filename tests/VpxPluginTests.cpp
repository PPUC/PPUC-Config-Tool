// Installing PPUC's plugin into VPX's settings folder (vpx/PluginInstall.h).

#include "TestSupport.h"

#include "io/Yaml.h"
#include "io/Zip.h"
#include "vpx/PluginInstall.h"

using namespace ppucconfig;
using test::expect;

namespace {

namespace fs = std::filesystem;

void enableTests()
{
    const std::vector<std::string>& sections = vpx::pluginSections();

    // VPX writes every setting with an empty value for its default.
    const std::string vpx = "[Player]\nSound = 1\n\n[Plugin.AltSound]\n; Enable: ...\nEnable = \n"
                            "Folder = x\n\n[Plugin.PUP]\nEnable = 0\nBGPadLeft = \n";
    const std::string enabled = vpx::enablePlugins(vpx, sections);
    expect(enabled == "[Player]\nSound = 1\n\n[Plugin.AltSound]\n; Enable: ...\nEnable = 1\n"
                      "Folder = x\n\n[Plugin.PUP]\nEnable = 1\nBGPadLeft = \n\n[Plugin.PPUC]\n"
                      "Enable = 1\n",
           "enablePlugins sets Enable and appends PPUC's section:\n" + enabled);
    expect(vpx::enablePlugins(enabled, sections) == enabled,
           "enablePlugins twice changes nothing");

    // A section without an Enable line gets one at its end; other sections' Enable stays.
    expect(vpx::enablePlugins("[Plugin.B2S]\nEnable = 0\n[Plugin.PPUC]\nX = 1\n", {"Plugin.PPUC"}) ==
               "[Plugin.B2S]\nEnable = 0\n[Plugin.PPUC]\nX = 1\nEnable = 1\n",
           "an Enable line is added to a section without one");

    // Windows line endings stay.
    expect(vpx::enablePlugins("[Plugin.PPUC]\r\nEnable = \r\n", {"Plugin.PPUC"}) ==
               "[Plugin.PPUC]\r\nEnable = 1\r\n",
           "CRLF is kept");

    expect(vpx::enablePlugins("", {"Plugin.PPUC"}) == "[Plugin.PPUC]\nEnable = 1\n",
           "an empty INI gets the section");

    // The scoreboard's priorities: an empty value is set, a missing section appended.
    const std::string priorities = vpx::setIniValues(
        "[Backglass]\r\nPriority.PUP = 3\r\nPriority.PPUC_Scoreboard = \r\n",
        vpx::scoreboardPriorities(), false);
    expect(priorities == "[Backglass]\r\nPriority.PUP = 3\r\nPriority.PPUC_Scoreboard = 100\r\n\r\n"
                         "[ScoreView]\r\nPriority.PPUC_Scoreboard = 100\r\n",
           "the scoreboard's priorities are set:\n" + priorities);
    expect(vpx::setIniValues(priorities, vpx::scoreboardPriorities(), false) == priorities,
           "set twice, the same");
    // A value set stays with keepSet, and is replaced without.
    const std::string own = "[Backglass]\nPriority.PPUC_Scoreboard = 4\n[ScoreView]\n";
    expect(vpx::setIniValues(own, vpx::scoreboardPriorities(), true) ==
               "[Backglass]\nPriority.PPUC_Scoreboard = 4\n[ScoreView]\nPriority.PPUC_Scoreboard = 100\n",
           "keepSet keeps a value set");
    expect(vpx::setIniValues(own, vpx::scoreboardPriorities(), false) ==
               "[Backglass]\nPriority.PPUC_Scoreboard = 100\n[ScoreView]\nPriority.PPUC_Scoreboard = 100\n",
           "without, it is replaced");
}

void settingsFolderTests()
{
    test::TemporaryFolder base;
    expect(!vpx::newestSettingsFolder(base.path()), "no settings folder before VPX started");
    expect(!vpx::newestSettingsFolder(base.path() / "missing"), "no base, no settings folder");
    fs::create_directories(base.path() / "10.8");
    fs::create_directories(base.path() / "10.10");
    fs::create_directories(base.path() / "10.9");
    fs::create_directories(base.path() / "notes");
    const std::optional<fs::path> newest = vpx::newestSettingsFolder(base.path());
    expect(newest && newest->filename() == "10.10", "the newest version folder, by number");
    expect(vpx::settingsVersion(base.path() / "10.8") < vpx::kMinimumVpx, "10.8 is too old");
    expect(!(vpx::settingsVersion(base.path() / "10.9") < vpx::kMinimumVpx), "10.9 will do");
    expect(!vpx::settingsVersion(base.path() / "notes"), "no version in another name");
}

void writePlugin(const fs::path& folder)
{
    fs::create_directories(folder / "lua");
    expect(io::writeTextFile(folder / "plugin.cfg", "id = \"PPUC\"\n"), "write plugin.cfg");
    expect(io::writeTextFile(folder / "plugin-ppuc.dylib", "binary"), "write the library");
    expect(io::writeTextFile(folder / "lua" / "kit.lua", "-- kit"), "write lua");
}

void installTests()
{
    test::TemporaryFolder work;
    const fs::path settings = work.path() / "10.9";
    fs::create_directories(settings);
    expect(io::writeTextFile(settings / "VPinballX.ini", "[Plugin.PUP]\nEnable = \n"), "ini");

    // From a folder with ppuc/ in it, as the unpacked zip.
    writePlugin(work.path() / "unpacked" / "ppuc");
    vpx::InstallResult result = vpx::installPlugin(work.path() / "unpacked", settings);
    expect(result.ok, "install from a folder: " + result.error);
    expect(fs::exists(settings / "plugins" / "ppuc" / "lua" / "kit.lua"), "the plugin's files");
    expect(io::readTextFile(settings / "VPinballX.ini.bak") == "[Plugin.PUP]\nEnable = \n",
           "the INI is kept as .bak");
    const std::optional<std::string> ini = io::readTextFile(settings / "VPinballX.ini");
    expect(ini && ini->find("[Plugin.PPUC]\nEnable = 1") != std::string::npos,
           "PPUC is switched on");
    expect(ini && ini->find("[Backglass]\nPriority.PPUC_Scoreboard = 100") != std::string::npos &&
               ini->find("[ScoreView]\nPriority.PPUC_Scoreboard = 100") != std::string::npos,
           "and its scoreboard put first on the Backglass and ScoreView windows");
    expect(!fs::exists(settings / "plugins" / ".ppuc-installing"), "no staging folder left");

    // From the release zip; replaces what was installed.
    const fs::path zip = work.path() / "ppuc-vpx-plugin.zip";
    {
        io::ZipWriter writer(zip);
        expect(writer.add("install.command", "#!/bin/sh\n"), "zip installer");
        expect(writer.add("ppuc/plugin.cfg", "id = \"PPUC\"\n"), "zip plugin.cfg");
        expect(writer.add("ppuc/plugin-ppuc.dylib", "binary 2"), "zip library");
        expect(writer.finish(), "zip finish");
    }
    result = vpx::installPlugin(zip, settings);
    expect(result.ok, "install from the zip: " + result.error);
    expect(io::readTextFile(settings / "plugins" / "ppuc" / "plugin-ppuc.dylib") == "binary 2",
           "the zip's library replaces the installed one");
    expect(!fs::exists(settings / "plugins" / "ppuc" / "lua"), "nothing of the old plugin stays");
    expect(!fs::exists(settings / "plugins" / "ppuc" / "install.command"),
           "only the ppuc folder of the zip is installed");

    // Not a plugin: the installed one stays.
    const fs::path other = work.path() / "other.zip";
    {
        io::ZipWriter writer(other);
        expect(writer.add("readme.txt", "x"), "zip readme");
        expect(writer.finish(), "zip finish");
    }
    result = vpx::installPlugin(other, settings);
    expect(!result.ok && !result.error.empty(), "a zip without ppuc/plugin.cfg is refused");
    expect(fs::exists(settings / "plugins" / "ppuc" / "plugin.cfg"),
           "a refused source leaves the installed plugin");

    result = vpx::installPlugin(zip, work.path() / "missing");
    expect(!result.ok, "a missing settings folder is refused");
}

} // namespace

void runVpxPluginTests()
{
    enableTests();
    settingsFolderTests();
    installTests();
}
