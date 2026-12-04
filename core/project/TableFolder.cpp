#include "project/TableFolder.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

#include "io/Json.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "project/VariantExport.h"
#include "runtime/Variants.h"

namespace ppucconfig::project {

using model::Asset;
using model::Component;
using model::Game;
using value::Value;

namespace {

constexpr const char* kIndexFile = ".index.json";
constexpr const char* kPupVideos = "pup/pupvideos/";

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.compare(0, prefix.size(), prefix) == 0;
}

bool endsWithNoCase(const std::string& text, const std::string& suffix)
{
    if (text.size() < suffix.size()) {
        return false;
    }
    return std::equal(suffix.begin(), suffix.end(), text.end() - static_cast<long>(suffix.size()),
                      [](char a, char b) {
                          return std::tolower(static_cast<unsigned char>(a)) ==
                                 std::tolower(static_cast<unsigned char>(b));
                      });
}

// The table and its backglass: files at the top of the folder.
bool isTableFile(const std::string& path)
{
    return path.find('/') == std::string::npos &&
           (endsWithNoCase(path, ".vpx") || endsWithNoCase(path, ".directb2s"));
}

// Whether a file of the game folder lies at the table folder's top rather than in ppuc/<game>/:
// where VPX's PinMAME, AltSound, PUP and B2S look for it.
bool atTableTop(const std::string& gamePath)
{
    return startsWith(gamePath, "pinmame/") || startsWith(gamePath, kPupVideos) ||
           isTableFile(gamePath);
}

// What a machine or VPX writes into a table folder while playing; never in a package.
bool isRunFile(const std::string& path)
{
    std::size_t start = 0;
    while (start < path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::string part = path.substr(start, slash - start);
        if (!part.empty() && part.front() == '.') {
            return true;
        }
        if (slash == std::string::npos) {
            break;
        }
        start = slash + 1;
    }
    // VPX's cache and its settings for the table's player, PinMAME's NVRAM and its other state.
    for (const char* folder : {"cache/", "user/", "pinmame/nvram/", "pinmame/cfg/",
                               "pinmame/snap/", "pinmame/sta/", "pinmame/ini/"}) {
        if (startsWith(path, folder)) {
            return true;
        }
    }
    if (startsWith(path, "ppuc/")) {
        const std::size_t slash = path.find('/', 5);
        if (slash != std::string::npos && startsWith(path.substr(slash + 1), "state/")) {
            return true;
        }
    }
    return endsWithNoCase(path, ".log") || endsWithNoCase(path, ".saving");
}

std::vector<std::string> filesUnder(const std::filesystem::path& folder)
{
    std::vector<std::string> files;
    std::error_code code;
    if (!std::filesystem::is_directory(folder, code)) {
        return files;
    }
    auto it = std::filesystem::recursive_directory_iterator(
        folder, std::filesystem::directory_options::skip_permission_denied, code);
    for (; !code && it != std::filesystem::recursive_directory_iterator(); it.increment(code)) {
        const std::string name = io::utf8FromPath(it->path().filename());
        if (!name.empty() && name.front() == '.') {
            if (it->is_directory(code)) {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (it->is_regular_file(code)) {
            files.push_back(io::utf8FromPath(it->path().lexically_relative(folder)));
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

// tables/.index.json: per table folder, the local files the last save wrote there as the
// variant's own ("own") and as copies of the machine's ("placed"). A save removes what it wrote
// before and does not write again; an open reads the placed copies as the machine's, not the
// variant's.
struct Index {
    std::map<std::string, std::set<std::string>> own;
    std::map<std::string, std::set<std::string>> placed;
};

Index readIndex(const std::filesystem::path& tables)
{
    Index index;
    const std::optional<std::string> text = io::readTextFile(tables / kIndexFile);
    if (!text) {
        return index;
    }
    const io::YamlParseResult parsed = io::parseJson(*text);
    auto read = [&](const char* key, std::map<std::string, std::set<std::string>>& into) {
        const Value* tablesValue = parsed.document.find(key);
        if (tablesValue && tablesValue->isMap()) {
            for (const Value::Member& member : tablesValue->members()) {
                for (const Value& file : member.second.items()) {
                    into[member.first].insert(file.text());
                }
            }
        }
    };
    read("own", index.own);
    read("placed", index.placed);
    return index;
}

bool writeIndex(const std::filesystem::path& tables, const Index& index)
{
    Value document = Value::map();
    document.set("comment", Value::string("Written by the PPUC config tool: the local files it "
                                          "keeps in each table folder. Do not edit."));
    auto write = [&](const char* key, const std::map<std::string, std::set<std::string>>& from) {
        Value tablesValue = Value::map();
        for (const auto& [table, files] : from) {
            Value list = Value::list();
            for (const std::string& file : files) {
                list.push(Value::string(file));
            }
            tablesValue.set(table, std::move(list));
        }
        document.set(key, std::move(tablesValue));
    };
    write("own", index.own);
    write("placed", index.placed);
    return io::writeTextFile(tables / kIndexFile, io::writeJson(document));
}

void removeFile(const std::filesystem::path& root, const std::string& path)
{
    if (!io::zipEntryIsSafe(path)) {
        return;
    }
    std::error_code code;
    std::filesystem::path file = root / io::pathFromUtf8(path);
    std::filesystem::remove(file, code);
    for (file = file.parent_path(); file != root && std::filesystem::is_empty(file, code);
         file = file.parent_path()) {
        std::filesystem::remove(file, code);
    }
}

} // namespace

bool isLocalFile(const std::string& gamePath)
{
    // The ROM too: a manufacturer's, not the project's to publish.
    return startsWith(gamePath, "pinmame/roms/") || startsWith(gamePath, "pinmame/altsound/") ||
           startsWith(gamePath, kPupVideos) || startsWith(gamePath, "music/") ||
           isTableFile(gamePath);
}

std::string tablePath(const std::string& gamePath, const std::string& gameName)
{
    if (startsWith(gamePath, kPupVideos)) {
        return gamePath.substr(4);
    }
    if (atTableTop(gamePath)) {
        return gamePath;
    }
    return "ppuc/" + gameName + "/" + gamePath;
}

std::optional<std::string> localGamePath(const std::string& path, const std::string& gameName)
{
    std::string gamePath;
    if (startsWith(path, "pupvideos/")) {
        gamePath = "pup/" + path;
    } else if (const std::string game = "ppuc/" + gameName + "/"; startsWith(path, game)) {
        gamePath = path.substr(game.size());
        if (atTableTop(gamePath)) {
            return std::nullopt;
        }
    } else {
        gamePath = path;
    }
    if (!isLocalFile(gamePath) || isRunFile(path) || tablePath(gamePath, gameName) != path) {
        return std::nullopt;
    }
    return gamePath;
}

std::filesystem::path tablesFolder(const std::filesystem::path& project)
{
    if (hasProjectExtension(project)) {
        std::filesystem::path name = project.stem();
        name += " tables";
        return project.parent_path() / name;
    }
    return project / kTablesFolder;
}

std::string tableFolderName(const Game& game, const Component& variant)
{
    const std::string name = variantFolderName(game, variant);
    return name == kSharedTable ? name + "-table" : name;
}

std::vector<std::filesystem::path> tablesIn(const std::filesystem::path& folder)
{
    std::vector<std::filesystem::path> tables;
    std::error_code code;
    for (const auto& entry : std::filesystem::directory_iterator(folder, code)) {
        const std::string name = io::utf8FromPath(entry.path().filename());
        if (entry.is_regular_file(code) && !name.empty() && name.front() != '.' &&
            endsWithNoCase(name, ".vpx")) {
            tables.push_back(entry.path());
        }
    }
    std::sort(tables.begin(), tables.end());
    return tables;
}

ExportResult writeTable(const Game& game, const std::string& variantId,
                        const std::filesystem::path& folder, std::vector<std::string>* written)
{
    ExportResult result;
    const Component* variant = game.find(variantId);
    if (!variant || variant->kind != model::ComponentKind::Variant) {
        result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "no such variant")));
        return result;
    }
    const std::string name = variantGameName(game, *variant);
    const Game resolved = runtime::resolveVariant(game, variantId);

    // The game folder, without what lies at the table folder's top.
    Game gamePart = resolved;
    std::vector<Asset> top;
    auto& assets = gamePart.assets();
    for (auto it = assets.begin(); it != assets.end();) {
        if (!model::isProjectMedia(it->path) && atTableTop(it->path)) {
            top.push_back(*it);
            it = assets.erase(it);
        } else {
            ++it;
        }
    }
    result = exportForDistribution(gamePart, folder / "ppuc" / io::pathFromUtf8(name));
    if (!result.ok) {
        return result;
    }
    if (written) {
        for (const Asset& asset : gamePart.assets()) {
            if (!model::isProjectMedia(asset.path)) {
                written->push_back(tablePath(asset.path, name));
            }
        }
    }
    for (const Asset& asset : top) {
        const std::string path = tablePath(asset.path, name);
        if (!io::zipEntryIsSafe(path) ||
            !copyAssetFile(asset, folder / io::pathFromUtf8(path))) {
            result.ok = false;
            result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot write %1"),
                                          io::utf8FromPath(folder / io::pathFromUtf8(path))));
            return result;
        }
        if (written) {
            written->push_back(path);
        }
    }

    // A custom game plays in place of each table's ROM.
    if (runtime::variantEngine(*variant) == "script") {
        const std::string yaml = sideLoadYaml(game, *variant, "ppuc/" + name);
        for (const std::filesystem::path& table : tablesIn(folder)) {
            std::filesystem::path file = table.parent_path() / table.stem();
            file += ".ppuc.yaml";
            if (io::readTextFile(file) == yaml) {
                continue;
            }
            std::string error;
            if (!io::writeTextFile(file, yaml, &error)) {
                result.ok = false;
                result.setError(text::literal(error));
                return result;
            }
        }
    }
    return result;
}

ExportResult exportTablePackage(const Game& game, const std::string& variantId,
                                const std::filesystem::path& folder,
                                const std::filesystem::path& zip)
{
    ExportResult result = writeTable(game, variantId, folder);
    if (!result.ok) {
        return result;
    }
    std::filesystem::path temporary = zip;
    temporary += ".saving";
    const std::string root = io::utf8FromPath(folder.filename());
    {
        io::ZipWriter writer(temporary);
        bool ok = writer.isOpen();
        for (const std::string& path : filesUnder(folder)) {
            if (!ok) {
                break;
            }
            if (isRunFile(path) || endsWithNoCase(path, ".ppuc.yaml.saving")) {
                continue;
            }
            // Media is stored as it is: it does not compress, and the zip is made sooner.
            const bool media = !endsWithNoCase(path, ".yaml") && !endsWithNoCase(path, ".ini") &&
                               !endsWithNoCase(path, ".lua") && !endsWithNoCase(path, ".md") &&
                               !endsWithNoCase(path, ".csv") && !endsWithNoCase(path, ".pup") &&
                               !endsWithNoCase(path, ".json") && !endsWithNoCase(path, ".vpx");
            ok = writer.addFile(root + "/" + path, folder / io::pathFromUtf8(path), media ? 0 : 6);
        }
        if (!ok || !writer.finish()) {
            result.ok = false;
            result.setError(text::literal(writer.error()));
            std::error_code code;
            std::filesystem::remove(temporary, code);
            return result;
        }
    }
    std::error_code code;
    std::filesystem::rename(temporary, zip, code);
    if (code) {
        std::filesystem::remove(temporary, code);
        result.ok = false;
        result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot replace %1"),
                                      io::utf8FromPath(zip)));
    }
    return result;
}

void readLocalFiles(Game& game, const std::filesystem::path& project)
{
    const std::filesystem::path tables = tablesFolder(project);
    std::error_code code;
    if (!std::filesystem::is_directory(tables, code)) {
        return;
    }
    const Index index = readIndex(tables);
    std::set<std::string> known;
    for (const Asset& asset : game.assets()) {
        known.insert(asset.path);
    }
    auto add = [&](const std::string& path, const std::filesystem::path& file) {
        if (known.insert(path).second) {
            Asset asset;
            asset.path = path;
            asset.sourceFile = file;
            game.assets().push_back(std::move(asset));
        }
    };
    for (const Component* variant : runtime::variants(game)) {
        const std::string name = tableFolderName(game, *variant);
        const std::string gameName = variantGameName(game, *variant);
        const std::filesystem::path folder = tables / io::pathFromUtf8(name);
        const auto placed = index.placed.find(name);
        for (const std::string& path : filesUnder(folder)) {
            if (placed != index.placed.end() && placed->second.count(path)) {
                continue;
            }
            if (const std::optional<std::string> gamePath = localGamePath(path, gameName)) {
                add(runtime::variantFilesPrefix(variant->id) + *gamePath,
                    folder / io::pathFromUtf8(path));
            }
        }
    }
    const std::filesystem::path shared = tables / kSharedTable;
    for (const std::string& path : filesUnder(shared)) {
        if (isLocalFile(path) && !isRunFile(path)) {
            add(path, shared / io::pathFromUtf8(path));
        }
    }
}

SaveResult writeLocalFiles(Game& game, const std::filesystem::path& project)
{
    SaveResult result;
    const std::filesystem::path tables = tablesFolder(project);
    std::error_code code;
    std::filesystem::create_directories(tables, code);
    // tables/ is not the repository's: it ignores itself, whatever the project's .gitignore says.
    if (!std::filesystem::exists(tables / ".gitignore", code)) {
        io::writeTextFile(tables / ".gitignore",
                          "# Local files of the PPUC config tool: tables, backglasses, packs, "
                          "music.\n*\n");
    }
    const Index before = readIndex(tables);
    Index now;
    // Where each local asset is kept from now on.
    std::map<std::string, std::filesystem::path> kept;

    for (const Component* variant : runtime::variants(game)) {
        const std::string name = tableFolderName(game, *variant);
        const std::string gameName = variantGameName(game, *variant);
        const std::filesystem::path folder = tables / io::pathFromUtf8(name);
        std::vector<std::string> written;
        // What the generator says of the game is the project's to say, not the table's.
        const ExportResult table = writeTable(game, variant->id, folder, &written);
        if (!table.ok) {
            result.setError(table.errorText);
            return result;
        }
        const std::string own = runtime::variantFilesPrefix(variant->id);
        std::set<std::string> ownPaths;
        for (const Asset& asset : game.assets()) {
            if (startsWith(asset.path, own) && isLocalFile(asset.path.substr(own.size()))) {
                const std::string path = tablePath(asset.path.substr(own.size()), gameName);
                ownPaths.insert(path);
                kept[asset.path] = folder / io::pathFromUtf8(path);
            }
        }
        for (const std::string& path : written) {
            if (ownPaths.count(path)) {
                now.own[name].insert(path);
            } else if (localGamePath(path, gameName)) {
                now.placed[name].insert(path);
            }
        }
    }
    // The machine's local files, kept at their game folder paths.
    const std::filesystem::path shared = tables / kSharedTable;
    for (const Asset& asset : game.assets()) {
        if (model::isProjectMedia(asset.path) || !isLocalFile(asset.path)) {
            continue;
        }
        const std::filesystem::path file = shared / io::pathFromUtf8(asset.path);
        if (!io::zipEntryIsSafe(asset.path) || !copyAssetFile(asset, file)) {
            result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot write %1"),
                                          io::utf8FromPath(file)));
            return result;
        }
        now.own[kSharedTable].insert(asset.path);
        kept[asset.path] = file;
    }

    // What the project no longer has: a file removed, or the table folder of a renamed variant.
    for (const auto* lists : {&before.own, &before.placed}) {
        for (const auto& [table, files] : *lists) {
            const std::filesystem::path folder = tables / io::pathFromUtf8(table);
            for (const std::string& path : files) {
                const bool stays = (now.own.count(table) && now.own.at(table).count(path)) ||
                                   (now.placed.count(table) && now.placed.at(table).count(path));
                if (!stays) {
                    removeFile(folder, path);
                }
            }
        }
    }
    if (!writeIndex(tables, now)) {
        result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot write %1"),
                                      io::utf8FromPath(tables / kIndexFile)));
        return result;
    }
    for (Asset& asset : game.assets()) {
        if (const auto it = kept.find(asset.path); it != kept.end()) {
            asset.sourceFile = it->second;
            asset.sourceZip.clear();
            asset.sourceEntry.clear();
            asset.bytes.reset();
        }
    }
    result.ok = true;
    return result;
}

} // namespace ppucconfig::project
