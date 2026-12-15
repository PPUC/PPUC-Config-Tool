#include "vpx/PluginInstall.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <system_error>

#ifdef __APPLE__
#include <sys/xattr.h>
#endif

#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"

namespace ppucconfig::vpx {

namespace fs = std::filesystem;

namespace {

constexpr const char* kPluginFolder = "ppuc";
constexpr const char* kPluginCfg = "plugin.cfg";

std::optional<std::pair<int, int>> versionOf(const std::string& name)
{
    const size_t dot = name.find('.');
    if (dot == 0 || dot == std::string::npos || dot + 1 == name.size()) {
        return std::nullopt;
    }
    for (size_t i = 0; i < name.size(); ++i) {
        if (i != dot && (name[i] < '0' || name[i] > '9')) {
            return std::nullopt;
        }
    }
    if (name.size() > 12) {
        return std::nullopt;
    }
    return std::make_pair(std::stoi(name.substr(0, dot)), std::stoi(name.substr(dot + 1)));
}

std::string trim(const std::string& text)
{
    const size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

// The section name of a "[Name]" line.
std::optional<std::string> sectionOf(const std::string& line)
{
    const std::string text = trim(line);
    if (text.size() < 2 || text.front() != '[' || text.back() != ']') {
        return std::nullopt;
    }
    return text.substr(1, text.size() - 2);
}

bool isEnableLine(const std::string& line)
{
    const std::string text = trim(line);
    if (text.rfind("Enable", 0) != 0) {
        return false;
    }
    return trim(text.substr(6)).rfind('=', 0) == 0;
}

#ifdef __APPLE__
// A downloaded zip marks every file it holds as quarantined, and macOS does not load a
// quarantined library that Apple has not notarized.
void removeQuarantine(const fs::path& folder)
{
    std::error_code code;
    removexattr(folder.c_str(), "com.apple.quarantine", XATTR_NOFOLLOW);
    for (fs::recursive_directory_iterator it(folder, code), end; !code && it != end;
         it.increment(code)) {
        removexattr(it->path().c_str(), "com.apple.quarantine", XATTR_NOFOLLOW);
    }
}
#endif

// Unpacks the zip's ppuc/ into `target`. The folder may be one level down (a zip of the folder
// that holds it).
bool unpackZip(const fs::path& zip, const fs::path& target, std::string* error)
{
    io::ZipReader reader(zip);
    if (!reader.isOpen()) {
        *error = "cannot open " + io::utf8FromPath(zip) + ": " + reader.error();
        return false;
    }
    // ppuc/plugin.cfg, or <folder>/ppuc/plugin.cfg.
    const std::string wanted = std::string(kPluginFolder) + "/" + kPluginCfg;
    std::string prefix;
    bool found = false;
    for (const std::string& name : reader.entryNames()) {
        const size_t slash = name.find('/');
        if (name == wanted || (slash != std::string::npos && name.substr(slash + 1) == wanted)) {
            prefix = name.substr(0, name.size() - std::string(kPluginCfg).size());
            found = true;
            break;
        }
    }
    if (!found) {
        *error = io::utf8FromPath(zip) + " is not a PPUC plugin zip: it has no ppuc/plugin.cfg";
        return false;
    }
    for (const std::string& name : reader.entryNames()) {
        if (name.rfind(prefix, 0) != 0 || !io::zipEntryIsSafe(name)) {
            continue;
        }
        const fs::path file = target / io::pathFromUtf8(name.substr(prefix.size()));
        std::error_code code;
        fs::create_directories(file.parent_path(), code);
        if (!reader.extractTo(name, file)) {
            *error = "cannot unpack " + name + ": " + reader.error();
            return false;
        }
    }
    return true;
}

// The ppuc folder a folder source names.
std::optional<fs::path> pluginFolderIn(const fs::path& source)
{
    std::error_code code;
    if (fs::is_regular_file(source, code) && source.filename() == kPluginCfg) {
        return source.parent_path();
    }
    if (fs::is_regular_file(source / kPluginCfg, code)) {
        return source;
    }
    if (fs::is_regular_file(source / kPluginFolder / kPluginCfg, code)) {
        return source / kPluginFolder;
    }
    return std::nullopt;
}

} // namespace

std::optional<std::pair<int, int>> settingsVersion(const fs::path& folder)
{
    return versionOf(io::utf8FromPath(folder.filename()));
}

const std::vector<std::string>& pluginSections()
{
    static const std::vector<std::string> sections = {"Plugin.PPUC", "Plugin.PUP",
                                                      "Plugin.AltSound"};
    return sections;
}

fs::path settingsBase()
{
    auto env = [](const char* name) -> std::string {
        const char* value = std::getenv(name);
        return value ? std::string(value) : std::string();
    };
#if defined(_WIN32)
    return io::pathFromUtf8(env("APPDATA")) / "VPinballX";
#elif defined(__APPLE__)
    return io::pathFromUtf8(env("HOME")) / "Library" / "Application Support" / "VPinballX";
#else
    const std::string data = env("XDG_DATA_HOME");
    return (data.empty() ? io::pathFromUtf8(env("HOME")) / ".local" / "share"
                         : io::pathFromUtf8(data)) /
           "VPinballX";
#endif
}

std::optional<fs::path> newestSettingsFolder(const fs::path& base)
{
    std::optional<std::pair<int, int>> best;
    std::optional<fs::path> folder;
    std::error_code code;
    for (fs::directory_iterator it(base, code), end; !code && it != end; it.increment(code)) {
        if (!it->is_directory(code)) {
            continue;
        }
        const std::optional<std::pair<int, int>> version =
            versionOf(io::utf8FromPath(it->path().filename()));
        if (version && (!best || *version > *best)) {
            best = version;
            folder = it->path();
        }
    }
    return folder;
}

std::string enablePlugins(const std::string& ini, const std::vector<std::string>& sections)
{
    const std::set<std::string> wanted(sections.begin(), sections.end());
    const std::string newline = ini.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < ini.size()) {
        const size_t end = ini.find('\n', start);
        lines.push_back(ini.substr(start, end == std::string::npos ? std::string::npos
                                                                   : end - start));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }

    std::string out;
    std::set<std::string> seen;
    std::set<std::string> done;
    std::string current;
    auto emit = [&](const std::string& line) {
        out += line;
        out += newline;
    };
    auto closeSection = [&] {
        if (wanted.count(current) && !done.count(current)) {
            emit("Enable = 1");
            done.insert(current);
        }
    };
    for (std::string line : lines) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (const std::optional<std::string> section = sectionOf(line)) {
            closeSection();
            current = *section;
            seen.insert(current);
            emit(line);
            continue;
        }
        if (wanted.count(current) && isEnableLine(line)) {
            if (!done.count(current)) {
                emit("Enable = 1");
                done.insert(current);
            }
            continue;
        }
        emit(line);
    }
    closeSection();
    for (const std::string& section : sections) {
        if (!seen.count(section)) {
            if (!out.empty()) {
                emit("");
            }
            emit("[" + section + "]");
            emit("Enable = 1");
        }
    }
    return out;
}

const std::vector<IniSetting>& scoreboardPriorities()
{
    static const std::vector<IniSetting> settings = {
        {"Backglass", "Priority.PPUC_Scoreboard", "100"},
        {"ScoreView", "Priority.PPUC_Scoreboard", "100"},
    };
    return settings;
}

std::string setIniValues(const std::string& ini, const std::vector<IniSetting>& settings,
                         bool keepSet)
{
    const std::string newline = ini.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < ini.size()) {
        const size_t end = ini.find('\n', start);
        lines.push_back(ini.substr(start, end == std::string::npos ? std::string::npos
                                                                   : end - start));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }

    std::string out;
    std::set<std::string> seen;
    std::vector<bool> done(settings.size(), false);
    std::string current;
    auto emit = [&](const std::string& line) {
        out += line;
        out += newline;
    };
    auto closeSection = [&] {
        for (size_t i = 0; i < settings.size(); ++i) {
            if (settings[i].section == current && !done[i]) {
                emit(settings[i].key + " = " + settings[i].value);
                done[i] = true;
            }
        }
    };
    for (std::string line : lines) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (const std::optional<std::string> section = sectionOf(line)) {
            closeSection();
            current = *section;
            seen.insert(current);
            emit(line);
            continue;
        }
        const size_t equals = line.find('=');
        bool handled = false;
        if (equals != std::string::npos) {
            const std::string key = trim(line.substr(0, equals));
            for (size_t i = 0; i < settings.size(); ++i) {
                if (settings[i].section != current || settings[i].key != key) {
                    continue;
                }
                if (!done[i]) {
                    const bool hasValue = !trim(line.substr(equals + 1)).empty();
                    emit(keepSet && hasValue ? line : key + " = " + settings[i].value);
                    done[i] = true;
                }
                handled = true;
                break;
            }
        }
        if (!handled) {
            emit(line);
        }
    }
    closeSection();
    for (size_t i = 0; i < settings.size(); ++i) {
        if (seen.count(settings[i].section)) {
            continue;
        }
        if (!out.empty()) {
            emit("");
        }
        emit("[" + settings[i].section + "]");
        for (size_t j = i; j < settings.size(); ++j) {
            if (settings[j].section == settings[i].section) {
                emit(settings[j].key + " = " + settings[j].value);
                done[j] = true;
            }
        }
        seen.insert(settings[i].section);
    }
    return out;
}

bool vpxIsRunning()
{
#if defined(_WIN32)
    FILE* pipe = _popen("tasklist /FO CSV /NH", "r");
    if (!pipe) {
        return false;
    }
    std::string list;
    char buffer[4096];
    while (const size_t read = fread(buffer, 1, sizeof buffer, pipe)) {
        list.append(buffer, read);
    }
    _pclose(pipe);
    return list.find("\"VPinballX") != std::string::npos;
#else
    return std::system("pgrep -x 'VPinballX(_BGFX|_GL)?' >/dev/null 2>&1") == 0;
#endif
}

InstallResult installPlugin(const fs::path& source, const fs::path& settings)
{
    InstallResult result;
    std::error_code code;
    if (!fs::is_directory(settings, code)) {
        result.error = io::utf8FromPath(settings) + " is not a folder";
        return result;
    }
    const fs::path plugins = settings / "plugins";
    result.pluginFolder = plugins / kPluginFolder;
    result.ini = settings / "VPinballX.ini";

    // Into a folder beside the installed plugin first, so a source that fails leaves that as it
    // was.
    const fs::path staging = plugins / ".ppuc-installing";
    fs::remove_all(staging, code);
    fs::create_directories(staging, code);
    if (code) {
        result.error = "cannot make " + io::utf8FromPath(staging) + ": " + code.message();
        return result;
    }
    auto cleanUp = [&] {
        std::error_code ignored;
        fs::remove_all(staging, ignored);
    };

    std::string ext = io::utf8FromPath(source.extension());
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".zip" && fs::is_regular_file(source, code)) {
        if (!unpackZip(source, staging, &result.error)) {
            cleanUp();
            return result;
        }
    } else if (const std::optional<fs::path> folder = pluginFolderIn(source)) {
        fs::copy(*folder, staging, fs::copy_options::recursive | fs::copy_options::copy_symlinks,
                 code);
        if (code) {
            result.error = "cannot copy " + io::utf8FromPath(*folder) + ": " + code.message();
            cleanUp();
            return result;
        }
    } else {
        result.error = io::utf8FromPath(source) +
                       " is not PPUC's plugin: neither its zip nor a folder with ppuc/plugin.cfg";
        cleanUp();
        return result;
    }
    if (!fs::is_regular_file(staging / kPluginCfg, code)) {
        result.error = io::utf8FromPath(source) + " has no plugin.cfg";
        cleanUp();
        return result;
    }

    fs::remove_all(result.pluginFolder, code);
    if (code) {
        result.error = "cannot replace " + io::utf8FromPath(result.pluginFolder) + ": " +
                       code.message();
        cleanUp();
        return result;
    }
    fs::rename(staging, result.pluginFolder, code);
    if (code) {
        result.error = "cannot move the plugin to " + io::utf8FromPath(result.pluginFolder) +
                       ": " + code.message();
        cleanUp();
        return result;
    }
#ifdef __APPLE__
    removeQuarantine(result.pluginFolder);
#endif

    std::string ini;
    if (fs::exists(result.ini, code)) {
        const std::optional<std::string> text = io::readTextFile(result.ini);
        if (!text) {
            result.error = "cannot read " + io::utf8FromPath(result.ini);
            return result;
        }
        ini = *text;
        result.backup = settings / "VPinballX.ini.bak";
        if (!io::writeTextFile(result.backup, ini, &result.error)) {
            return result;
        }
    }
    if (!io::writeTextFile(result.ini, setIniValues(enablePlugins(ini, pluginSections()), scoreboardPriorities(), false), &result.error)) {
        return result;
    }
    result.ok = true;
    return result;
}

} // namespace ppucconfig::vpx
