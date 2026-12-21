#include "runtime/PupPackSource.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>
#include <system_error>

#include "io/Utf8Path.h"
#include "io/Zip.h"
#include "project/ProjectFile.h"

namespace ppucconfig::runtime {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string trim(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.size() >= prefix.size() && lower(text.substr(0, prefix.size())) == lower(prefix);
}

bool endsWith(const std::string& text, const std::string& suffix)
{
    return text.size() >= suffix.size() &&
           lower(text.substr(text.size() - suffix.size())) == lower(suffix);
}

std::string fileName(const std::string& path)
{
    const std::size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string parentOf(const std::string& path)
{
    const std::size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

bool isMedia(const std::string& path)
{
    static const std::set<std::string> media = {
        "mp4", "m4v", "mov", "avi", "mkv", "webm", "f4v", "flv", "wmv", "mpg", "mpeg",
        "png", "jpg", "jpeg", "gif", "apng", "webp", "mp3", "ogg", "wav", "m4a", "flac"};
    const std::size_t dot = path.find_last_of('.');
    return dot != std::string::npos && media.count(lower(path.substr(dot + 1))) > 0;
}

// A wildcard as cmd's copy takes it: '*' any run, '?' one character, case ignored.
bool wildcardMatch(const std::string& pattern, const std::string& name)
{
    const std::string p = lower(pattern);
    const std::string n = lower(name);
    std::size_t pi = 0;
    std::size_t ni = 0;
    std::size_t star = std::string::npos;
    std::size_t mark = 0;
    while (ni < n.size()) {
        if (pi < p.size() && (p[pi] == '?' || p[pi] == n[ni])) {
            ++pi;
            ++ni;
        } else if (pi < p.size() && p[pi] == '*') {
            star = pi++;
            mark = ni;
        } else if (star != std::string::npos) {
            pi = star + 1;
            ni = ++mark;
        } else {
            return false;
        }
    }
    while (pi < p.size() && p[pi] == '*') {
        ++pi;
    }
    return pi == p.size();
}

// The words of a batch line, quotes taken out ("a b" c -> [a b, c]).
std::vector<std::string> words(const std::string& line)
{
    std::vector<std::string> result;
    std::string word;
    bool quoted = false;
    bool any = false;
    for (const char c : line) {
        if (c == '"') {
            quoted = !quoted;
            any = true;
        } else if (!quoted && (c == ' ' || c == '\t')) {
            if (any) {
                result.push_back(word);
            }
            word.clear();
            any = false;
        } else {
            word += c;
            any = true;
        }
    }
    if (any) {
        result.push_back(word);
    }
    return result;
}

std::string slashes(std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    while (startsWith(path, "./")) {
        path = path.substr(2);
    }
    return path;
}

// What a batch file of an option does: plain copy/xcopy lines from below the pack's folder onto
// it, as relative paths; everything else is listed. The files of the source are the pack's,
// relative to its folder.
void readScript(const std::string& text, const std::vector<std::string>& packFiles,
                std::vector<std::pair<std::string, std::string>>* copies,
                std::vector<std::string>* unknown, std::string* fromFolder)
{
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        line = trim(line);
        const std::string low = lower(line);
        if (line.empty() || low == "@echo off" || low == "echo off" || startsWith(low, "rem ") ||
            low == "rem" || startsWith(low, "rem\t") || startsWith(low, "@rem") ||
            startsWith(low, "::") || startsWith(low, "echo ") || startsWith(low, "@echo ") ||
            low == "pause" || low == "cls" || low == "exit" || startsWith(low, "title ")) {
            continue;
        }
        std::vector<std::string> parts = words(line);
        if (!parts.empty() && parts[0].front() == '@') {
            parts[0] = parts[0].substr(1);
        }
        const std::string command = parts.empty() ? std::string() : lower(parts[0]);
        if (command != "copy" && command != "xcopy") {
            unknown->push_back(line);
            continue;
        }
        std::vector<std::string> paths;
        bool recurse = false;
        for (std::size_t i = 1; i < parts.size(); ++i) {
            if (parts[i].size() > 1 && parts[i][0] == '/') {
                const std::string flag = lower(parts[i]);
                recurse = recurse || flag == "/s" || flag == "/e";
                continue;
            }
            paths.push_back(slashes(parts[i]));
        }
        // A copy into the pack's own folder (no destination, or "." or the folder itself).
        const bool intoPack = paths.size() == 1 ||
                              (paths.size() == 2 && (paths[1].empty() || paths[1] == "." ||
                                                     paths[1] == "./"));
        if (paths.empty() || !intoPack || paths[0].find("..") != std::string::npos ||
            paths[0].find(':') != std::string::npos || paths[0].front() == '/') {
            unknown->push_back(line);
            continue;
        }
        const std::string pattern = fileName(paths[0]);
        const std::string folder = parentOf(paths[0]);
        if (fromFolder->empty()) {
            *fromFolder = folder;
        }
        bool matched = false;
        for (const std::string& file : packFiles) {
            if (!startsWith(file, folder)) {
                continue;
            }
            const std::string rest = file.substr(folder.size());
            const std::size_t slash = rest.find('/');
            if (slash != std::string::npos && !recurse) {
                continue;
            }
            if (wildcardMatch(pattern, fileName(rest))) {
                copies->emplace_back(file, rest);
                matched = true;
            }
        }
        if (!matched) {
            unknown->push_back(line + "  (copies nothing in the pack)");
        }
    }
}

} // namespace

std::vector<PupWindow> pupPackWindows(const PupPack& pack)
{
    PupLayout every;
    every.backglass = {true, 1920, 1080};
    every.scoreView = {true, 1920, 1080};
    every.topper = {true, 1920, 1080};
    std::vector<PupWindow> windows;
    for (const PupScreenPlacement& placement : placePupScreens(pack, every)) {
        if (std::find(windows.begin(), windows.end(), placement.window) == windows.end()) {
            windows.push_back(placement.window);
        }
    }
    std::sort(windows.begin(), windows.end());
    return windows;
}

PupPackSource readPupPackSource(const fs::path& origin)
{
    PupPackSource source;
    source.origin = origin;
    std::error_code error;
    if (fs::is_directory(origin, error)) {
        for (fs::recursive_directory_iterator it(origin, error), end; !error && it != end;
             it.increment(error)) {
            if (!it->is_regular_file(error)) {
                continue;
            }
            model::Asset asset;
            asset.path = io::utf8FromPath(fs::relative(it->path(), origin, error));
            std::replace(asset.path.begin(), asset.path.end(), '\\', '/');
            if (asset.path.find("__MACOSX/") != std::string::npos ||
                fileName(asset.path) == ".DS_Store") {
                continue;
            }
            asset.sourceFile = it->path();
            source.assets.push_back(std::move(asset));
        }
    } else {
        io::ZipReader reader(origin);
        if (!reader.isOpen()) {
            source.notes.push_back(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is no zip and no folder."),
                io::utf8FromPath(origin)));
            return source;
        }
        source.zip = true;
        for (const std::string& name : reader.entryNames()) {
            // macOS's resource forks and Finder files are no part of a pack.
            if (!io::zipEntryIsSafe(name) || name.find("__MACOSX/") != std::string::npos ||
                fileName(name) == ".DS_Store") {
                continue;
            }
            model::Asset asset;
            asset.path = name;
            asset.sourceZip = origin;
            asset.sourceEntry = name;
            source.assets.push_back(std::move(asset));
        }
    }
    std::sort(source.assets.begin(), source.assets.end(),
              [](const model::Asset& a, const model::Asset& b) { return a.path < b.path; });

    // Pack folders: the folders with a screens.pup, those inside an option's folder left out
    // (an option folder holds a screens.pup as well).
    std::set<std::string> optionFolders;
    for (const model::Asset& asset : source.assets) {
        if (lower(fileName(asset.path)) != "screens.pup") {
            continue;
        }
        const std::string folder = parentOf(asset.path);
        const std::string low = lower(folder);
        if (low.find("pup-pack_options/") != std::string::npos ||
            low.find("pup-pack options/") != std::string::npos ||
            low.find("options/") != std::string::npos) {
            optionFolders.insert(folder);
            continue;
        }
        PupPackCandidate candidate;
        candidate.folder = folder;
        std::string trimmed = folder.empty() ? io::utf8FromPath(origin.stem()) : folder;
        if (!trimmed.empty() && trimmed.back() == '/') {
            trimmed.pop_back();
        }
        candidate.name = fileName(trimmed);
        source.packs.push_back(candidate);
    }
    for (PupPackCandidate& candidate : source.packs) {
        for (const model::Asset& asset : source.assets) {
            if (!startsWith(asset.path, candidate.folder)) {
                continue;
            }
            const std::string rest = asset.path.substr(candidate.folder.size());
            if (startsWith(rest, "PuPCapture/")) {
                candidate.hasCapture = true;
            } else if (isMedia(rest) && rest.find('/') != std::string::npos &&
                       !std::any_of(optionFolders.begin(), optionFolders.end(),
                                    [&](const std::string& option) {
                                        return startsWith(asset.path, option);
                                    })) {
                ++candidate.mediaFiles;
            }
        }
    }
    if (source.packs.empty()) {
        source.notes.push_back(text::message(QT_TRANSLATE_NOOP(
            "ppucconfig::core", "There is no PUP pack in it: no folder has a screens.pup.")));
        return source;
    }
    for (std::size_t i = 0; i < source.packs.size(); ++i) {
        if (source.chosen < 0 || source.packs[i].mediaFiles >
                                     source.packs[static_cast<std::size_t>(source.chosen)].mediaFiles) {
            source.chosen = static_cast<int>(i);
        }
    }
    const PupPackCandidate& chosen = source.packs[static_cast<std::size_t>(source.chosen)];
    if (!chosen.hasCapture) {
        for (const PupPackCandidate& other : source.packs) {
            if (other.hasCapture && other.folder != chosen.folder) {
                source.captureFrom = other.folder;
                break;
            }
        }
    }
    source.suggestedName = chosen.name;
    if (endsWith(source.suggestedName, "b2s") && source.suggestedName.size() > 3) {
        source.suggestedName = source.suggestedName.substr(0, source.suggestedName.size() - 3);
    }

    // The chosen pack's files, relative to it, for the options and their scripts.
    std::vector<std::string> packFiles;
    for (const model::Asset& asset : source.assets) {
        if (startsWith(asset.path, chosen.folder)) {
            packFiles.push_back(asset.path.substr(chosen.folder.size()));
        }
    }
    std::map<std::string, PupPackOption> byFolder;
    for (const std::string& optionFolder : optionFolders) {
        if (!startsWith(optionFolder, chosen.folder)) {
            continue;
        }
        PupPackOption option;
        option.folder = optionFolder.substr(chosen.folder.size());
        std::string trimmed = option.folder;
        trimmed.pop_back();
        option.name = fileName(trimmed);
        byFolder[lower(option.folder)] = option;
    }
    // The batch files beside the pack's .pup files, each applying one option.
    for (const std::string& file : packFiles) {
        if (file.find('/') != std::string::npos ||
            (!endsWith(file, ".bat") && !endsWith(file, ".cmd"))) {
            continue;
        }
        const auto asset = std::find_if(source.assets.begin(), source.assets.end(),
                                        [&](const model::Asset& a) {
                                            return a.path == chosen.folder + file;
                                        });
        const std::optional<std::string> text =
            asset == source.assets.end() ? std::nullopt : project::readAsset(*asset);
        if (!text) {
            continue;
        }
        std::vector<std::pair<std::string, std::string>> copies;
        std::vector<std::string> unknown;
        std::string from;
        readScript(*text, packFiles, &copies, &unknown, &from);
        const auto option = byFolder.find(lower(from));
        if (option == byFolder.end()) {
            source.notes.push_back(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "%1 applies no option folder the import knows; it is left out."),
                file));
            continue;
        }
        option->second.script = file;
        option->second.copies = copies;
        option->second.unknownLines = unknown;
    }
    for (auto& [key, option] : byFolder) {
        if (option.script.empty()) {
            // No script: the folder's files over the pack, as they are.
            for (const std::string& file : packFiles) {
                if (startsWith(file, option.folder)) {
                    option.copies.emplace_back(file, file.substr(option.folder.size()));
                }
            }
        }
        source.options.push_back(option);
    }
    std::sort(source.options.begin(), source.options.end(),
              [](const PupPackOption& a, const PupPackOption& b) { return a.name < b.name; });
    for (PupPackOption& option : source.options) {
        const PupPack pack =
            readPupPack(pupPackAssets(source, &option, "pack"), "pack/");
        option.windows = pupPackWindows(pack);
    }

    // A readme at the top or beside the pack.
    for (const model::Asset& asset : source.assets) {
        const std::string name = lower(fileName(asset.path));
        if (name.rfind("readme", 0) == 0 && endsWith(name, ".txt") &&
            asset.path.find('/', chosen.folder.size()) == std::string::npos) {
            if (const std::optional<std::string> text = project::readAsset(asset)) {
                source.readme = *text;
                break;
            }
        }
    }
    return source;
}

std::vector<model::Asset> pupPackAssets(const PupPackSource& source, const PupPackOption* option,
                                        const std::string& name)
{
    std::vector<model::Asset> assets;
    if (!source.usable()) {
        return assets;
    }
    const PupPackCandidate& chosen = source.packs[static_cast<std::size_t>(source.chosen)];
    std::map<std::string, std::size_t> byPath;
    auto put = [&](const model::Asset& from, const std::string& relative) {
        model::Asset asset = from;
        asset.path = name + "/" + relative;
        const std::string key = lower(relative);
        if (const auto found = byPath.find(key); found != byPath.end()) {
            assets[found->second] = asset;
        } else {
            byPath[key] = assets.size();
            assets.push_back(std::move(asset));
        }
    };
    std::map<std::string, const model::Asset*> packFiles;
    for (const model::Asset& asset : source.assets) {
        if (startsWith(asset.path, chosen.folder)) {
            packFiles[asset.path.substr(chosen.folder.size())] = &asset;
        }
    }
    for (const auto& [relative, asset] : packFiles) {
        const std::string low = lower(relative);
        const bool optionFile = std::any_of(source.options.begin(), source.options.end(),
                                            [&](const PupPackOption& o) {
                                                return startsWith(relative, o.folder);
                                            });
        // Option folders, the scripts and readmes are the download's, not the pack's.
        if (optionFile || ((endsWith(low, ".bat") || endsWith(low, ".cmd") ||
                            (low.rfind("readme", 0) == 0 && endsWith(low, ".txt"))) &&
                           relative.find('/') == std::string::npos)) {
            continue;
        }
        put(*asset, relative);
    }
    if (!source.captureFrom.empty()) {
        for (const model::Asset& asset : source.assets) {
            if (startsWith(asset.path, source.captureFrom + "PuPCapture/")) {
                const std::string relative = asset.path.substr(source.captureFrom.size());
                if (!byPath.count(lower(relative))) {
                    put(asset, relative);
                }
            }
        }
    }
    if (option) {
        for (const auto& [from, to] : option->copies) {
            if (const auto found = packFiles.find(from); found != packFiles.end()) {
                put(*found->second, to);
            }
        }
    }
    return assets;
}

} // namespace ppucconfig::runtime
