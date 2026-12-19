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
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "vpx/PluginInstall.h"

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

// VPX's settings for one table, <Table>.ini beside the table (laid over VPinballX.ini: its
// windows, say). A project file, not a local one: it is the project's own text. ppuc.ini is the
// game folder's, never this.
bool isTableSettingsFile(const std::string& path)
{
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return path.find('/') == std::string::npos && endsWithNoCase(path, ".ini") &&
           lower != "ppuc.ini";
}

// Whether a file of the game folder lies at the table folder's top rather than in ppuc/<game>/:
// where VPX's PinMAME, AltSound, PUP and B2S look for it, and VPX for a table's settings.
bool atTableTop(const std::string& gamePath)
{
    return startsWith(gamePath, "pinmame/") || startsWith(gamePath, kPupVideos) ||
           isTableFile(gamePath) || isTableSettingsFile(gamePath);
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
// variant's. "variants": whose each table folder is, and the name of its game folder: the
// folder's name follows the machine's and the variant's titles (and the ROM), so a variant whose
// name changed finds its folder by its id.
struct Table {
    std::string variant;
    std::string game;
};

struct Index {
    std::map<std::string, std::set<std::string>> own;
    std::map<std::string, std::set<std::string>> placed;
    std::map<std::string, Table> variants;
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
    if (const Value* variants = parsed.document.find("variants"); variants && variants->isMap()) {
        for (const Value::Member& member : variants->members()) {
            const Value* id = member.second.find("variant");
            const Value* game = member.second.find("game");
            if (id && !id->text().empty() && game && !game->text().empty()) {
                index.variants[member.first] = {id->text(), game->text()};
            }
        }
    }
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
    Value variants = Value::map();
    for (const auto& [table, of] : index.variants) {
        Value entry = Value::map();
        entry.set("variant", Value::string(of.variant));
        entry.set("game", Value::string(of.game));
        variants.set(table, std::move(entry));
    }
    document.set("variants", std::move(variants));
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

// The one game folder in a table folder's ppuc/, if it has one.
std::optional<std::string> onlyGameIn(const std::filesystem::path& folder)
{
    std::optional<std::string> game;
    std::error_code code;
    for (const auto& entry : std::filesystem::directory_iterator(folder / "ppuc", code)) {
        const std::string name = io::utf8FromPath(entry.path().filename());
        if (!entry.is_directory(code) || name.empty() || name.front() == '.') {
            continue;
        }
        if (game) {
            return std::nullopt;
        }
        game = name;
    }
    return game;
}

// A table folder and its game folder's name.
struct Place {
    std::string folder;
    std::string game;
};

// Where a variant's table folder was at the last save, and the name of its game folder there.
// By the variant's id in the index; an index written before it knew the ids: the one table folder
// no variant is named for, when the project has one variant. Else where it is now.
Place previousTable(const Index& index, const std::filesystem::path& tables, const Game& game,
                    const Component& variant)
{
    const std::string name = tableFolderName(game, variant);
    const std::string gameName = variantGameName(game, variant);
    std::error_code code;
    for (const auto& [folder, table] : index.variants) {
        if (table.variant == variant.id &&
            std::filesystem::is_directory(tables / io::pathFromUtf8(folder), code)) {
            return {folder, table.game};
        }
    }
    if (index.variants.empty() && !index.own.count(name) && !index.placed.count(name) &&
        runtime::variants(game).size() == 1) {
        std::set<std::string> others;
        for (const auto* lists : {&index.own, &index.placed}) {
            for (const auto& entry : *lists) {
                if (entry.first != kSharedTable) {
                    others.insert(entry.first);
                }
            }
        }
        if (others.size() == 1) {
            const std::filesystem::path folder = tables / io::pathFromUtf8(*others.begin());
            if (std::filesystem::is_directory(folder, code)) {
                return {*others.begin(), onlyGameIn(folder).value_or(gameName)};
            }
        }
    }
    return {name, gameName};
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
                        const std::filesystem::path& folder, std::vector<std::string>* written,
                        const std::optional<std::filesystem::path>& project)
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
    // The backglass the fields name, beside the tables below.
    const std::optional<std::filesystem::path> backglass = backglassOf(game, variantId, project);
    // What the files at the top make the game play with -- a PUP or AltSound pack, a B2S
    // backglass -- follows from the variant with them, as in a machine's export of the variant:
    // without them the game part would not derive it.
    {
        Value& fields = gamePart.game().fields;
        Value* ini = fields.find(runtime::kGameIni);
        if (!ini || !ini->isMap()) {
            fields.set(runtime::kGameIni, Value::map());
            ini = fields.find(runtime::kGameIni);
        }
        std::vector<runtime::DerivedIniKey> derivedKeys = runtime::derivedIniKeys(resolved);
        if (backglass) {
            derivedKeys.push_back({"Runtime", "B2S", "true", runtime::DerivedReason::Backglass});
        }
        for (const runtime::DerivedIniKey& derived : derivedKeys) {
            Value* section = ini->find(derived.section);
            if (section && section->isMap() && section->find(derived.key)) {
                continue;
            }
            if (!section || !section->isMap()) {
                ini->set(derived.section, Value::map());
                section = ini->find(derived.section);
            }
            section->set(derived.key, Value::string(derived.value));
        }
    }
    std::vector<std::string> gameFiles;
    removeAuthoringFiles(folder / "ppuc" / io::pathFromUtf8(name));
    result = exportForDistribution(gamePart, folder / "ppuc" / io::pathFromUtf8(name), &gameFiles);
    if (!result.ok) {
        return result;
    }
    if (written) {
        for (const std::string& path : gameFiles) {
            written->push_back("ppuc/" + name + "/" + path);
        }
    }
    for (const Asset& asset : top) {
        if (isAuthoringFile(asset.path)) {
            continue;
        }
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

    // The backglass the fields name: beside each table, by its name, as VPX finds it.
    if (backglass) {
        for (const std::filesystem::path& table : tablesIn(folder)) {
            std::filesystem::path target = table.parent_path() / table.stem();
            target += ".directb2s";
            std::error_code code;
            const bool same = std::filesystem::exists(target, code) &&
                              (std::filesystem::equivalent(*backglass, target, code) ||
                               std::filesystem::file_size(*backglass, code) ==
                                   std::filesystem::file_size(target, code));
            if (!same) {
                std::filesystem::path temporary = target;
                temporary += ".copying";
                std::filesystem::copy_file(*backglass, temporary,
                                           std::filesystem::copy_options::overwrite_existing, code);
                if (!code) {
                    std::filesystem::rename(temporary, target, code);
                }
                if (code) {
                    std::error_code ignored;
                    std::filesystem::remove(temporary, ignored);
                    result.ok = false;
                    result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot write %1"),
                                                  io::utf8FromPath(target)));
                    return result;
                }
            }
            if (written) {
                written->push_back(io::utf8FromPath(target.filename()));
            }
        }
    }

    // A custom game plays in place of each table's ROM.
    if (runtime::variantEngine(*variant) == "script") {
        const std::string yaml = sideLoadYaml(game, *variant, "ppuc/" + name);
        // With a scoreboard, the table's own settings put PPUC's scoreboard first on VPX's
        // Backglass and ScoreView windows (vpx::scoreboardPriorities): it draws the B2S and
        // PUP's scene itself, and a cabinet's VPinballX.ini often ranks PUP above it. A value the
        // project's <Table>.ini sets stays.
        const bool scoreboard = std::find(gameFiles.begin(), gameFiles.end(),
                                          "scoreboard/scoreboard.yaml") != gameFiles.end();
        for (const std::filesystem::path& table : tablesIn(folder)) {
            if (scoreboard) {
                std::filesystem::path iniFile = table.parent_path() / table.stem();
                iniFile += ".ini";
                std::error_code code;
                const std::string before = std::filesystem::is_regular_file(iniFile, code)
                                               ? io::readTextFile(iniFile).value_or(std::string())
                                               : std::string();
                const std::string after =
                    vpx::setIniValues(before, vpx::scoreboardPriorities(), true);
                if (written) {
                    written->push_back(io::utf8FromPath(iniFile.filename()));
                }
                if (after != before) {
                    std::string error;
                    if (!io::writeTextFile(iniFile, after, &error)) {
                        result.ok = false;
                        result.setError(text::literal(error));
                        return result;
                    }
                }
            }
            std::filesystem::path file = table.parent_path() / table.stem();
            file += ".ppuc.yaml";
            if (written) {
                written->push_back(io::utf8FromPath(file.filename()));
            }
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
                                const std::filesystem::path& zip,
                                const std::optional<std::filesystem::path>& project)
{
    // What the table needs, as the project writes it: not what else lies in the folder (a copy
    // kept by hand, VPX's statistics in <Table>.info), nor what playing wrote, nor the ROM (a
    // manufacturer's, not the project's to pass on; a player brings it as for any table).
    std::vector<std::string> written;
    ExportResult result = writeTable(game, variantId, folder, &written, project);
    if (!result.ok) {
        return result;
    }
    std::sort(written.begin(), written.end());
    written.erase(std::unique(written.begin(), written.end()), written.end());
    std::filesystem::path temporary = zip;
    temporary += ".saving";
    const std::string root = io::utf8FromPath(folder.filename());
    {
        io::ZipWriter writer(temporary);
        bool ok = writer.isOpen();
        for (const std::string& path : written) {
            if (!ok) {
                break;
            }
            if (isRunFile(path) || startsWith(path, "pinmame/roms/")) {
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
        // Where the last save left it: a renamed variant's files are still there.
        const Place table = previousTable(index, tables, game, *variant);
        const std::string& name = table.folder;
        const std::string& gameName = table.game;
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

SaveResult writeLocalFiles(Game& game, const std::filesystem::path& project,
                           const std::function<void(text::Message)>& step)
{
    SaveResult result;
    const auto begin = [&](text::Message message) {
        if (step) {
            step(std::move(message));
        }
    };
    const std::filesystem::path tables = tablesFolder(project);
    std::error_code code;
    std::filesystem::create_directories(tables, code);
    // tables/ is not the repository's: it ignores itself, whatever the project's .gitignore says.
    if (!std::filesystem::exists(tables / ".gitignore", code)) {
        io::writeTextFile(tables / ".gitignore",
                          "# Local files of the PPUC config tool: tables, backglasses, packs, "
                          "music.\n*\n");
    }
    Index before = readIndex(tables);
    Index now;
    // Where each local asset is kept from now on.
    std::map<std::string, std::filesystem::path> kept;

    // A variant whose table folder or game folder is named anew (the machine's title, the
    // variant's, its ROM): its folder moves, with all in it, and what is read from there follows.
    // When the new name is taken, the files are copied from the old folder and removed there.
    for (const Component* variant : runtime::variants(game)) {
        const std::string name = tableFolderName(game, *variant);
        const std::string gameName = variantGameName(game, *variant);
        const Place was = previousTable(before, tables, game, *variant);
        if (was.folder == name && was.game == gameName) {
            continue;
        }
        const std::filesystem::path from = tables / io::pathFromUtf8(was.folder);
        const std::filesystem::path to = tables / io::pathFromUtf8(name);
        bool moved = was.folder == name;
        if (!moved && !std::filesystem::exists(to, code)) {
            std::filesystem::rename(from, to, code);
            moved = !code;
        }
        if (!moved) {
            continue;
        }
        const std::string oldGame = "ppuc/" + was.game + "/";
        bool gameMoved = false;
        if (was.game != gameName) {
            const std::filesystem::path games = to / "ppuc";
            if (std::filesystem::is_directory(games / io::pathFromUtf8(was.game), code) &&
                !std::filesystem::exists(games / io::pathFromUtf8(gameName), code)) {
                std::filesystem::rename(games / io::pathFromUtf8(was.game),
                                        games / io::pathFromUtf8(gameName), code);
                gameMoved = !code;
            }
        }
        auto movedPath = [&](const std::string& path) {
            return gameMoved && startsWith(path, oldGame)
                       ? "ppuc/" + gameName + "/" + path.substr(oldGame.size())
                       : path;
        };
        for (Asset& asset : game.assets()) {
            if (asset.sourceFile.empty()) {
                continue;
            }
            const std::string relative =
                io::utf8FromPath(asset.sourceFile.lexically_relative(from));
            if (!relative.empty() && relative != "." && !startsWith(relative, "..")) {
                asset.sourceFile = to / io::pathFromUtf8(movedPath(relative));
            }
        }
        for (auto* lists : {&before.own, &before.placed}) {
            const auto it = lists->find(was.folder);
            if (it == lists->end()) {
                continue;
            }
            std::set<std::string> files;
            for (const std::string& path : it->second) {
                files.insert(movedPath(path));
            }
            lists->erase(it);
            (*lists)[name].insert(files.begin(), files.end());
        }
    }

    for (const Component* variant : runtime::variants(game)) {
        const std::string name = tableFolderName(game, *variant);
        const std::string gameName = variantGameName(game, *variant);
        const std::filesystem::path folder = tables / io::pathFromUtf8(name);
        now.variants[name] = {variant->id, gameName};
        begin(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Writing the table folder %1"),
                            name));
        std::vector<std::string> written;
        // What the generator says of the game is the project's to say, not the table's.
        const ExportResult table = writeTable(game, variant->id, folder, &written, project);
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
    begin(text::message(
        QT_TRANSLATE_NOOP("ppucconfig::core", "Writing the machine's local files")));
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
    begin(text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                          "Removing what the project no longer has")));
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

std::filesystem::path projectBase(const std::filesystem::path& project)
{
    return hasProjectExtension(project) ? project.parent_path() : project;
}

std::filesystem::path vpxTablesFolder(const std::filesystem::path& project)
{
    return tablesFolder(project) / kVpxTablesFolder;
}

std::optional<std::filesystem::path> tableFile(const std::string& value,
                                               const std::optional<std::filesystem::path>& project)
{
    if (value.empty()) {
        return std::nullopt;
    }
    const std::filesystem::path path = io::pathFromUtf8(value);
    if (path.is_absolute()) {
        return path;
    }
    if (!project) {
        return std::nullopt;
    }
    return projectBase(*project) / path;
}

namespace {

// `file` relative to `folder` when it is in it.
std::optional<std::filesystem::path> under(const std::filesystem::path& file,
                                           const std::filesystem::path& folder)
{
    std::error_code code;
    const std::filesystem::path base = std::filesystem::weakly_canonical(folder, code);
    if (code) {
        return std::nullopt;
    }
    const std::filesystem::path target = std::filesystem::weakly_canonical(file, code);
    if (code) {
        return std::nullopt;
    }
    const std::filesystem::path relative = target.lexically_relative(base);
    if (relative.empty() || relative == "." || *relative.begin() == "..") {
        return std::nullopt;
    }
    return relative;
}

} // namespace

std::string tableValue(const std::filesystem::path& file,
                       const std::optional<std::filesystem::path>& project)
{
    if (project) {
        if (const std::optional<std::filesystem::path> relative = under(file, projectBase(*project))) {
            return io::utf8FromPath(relative->generic_string());
        }
    }
    return io::utf8FromPath(file.generic_string());
}

bool isCopiedTable(const std::filesystem::path& file, const std::filesystem::path& project)
{
    return under(file, vpxTablesFolder(project)).has_value();
}

std::optional<std::filesystem::path> copyTableIntoProject(const std::filesystem::path& file,
                                                          const std::filesystem::path& project,
                                                          text::Message* error)
{
    auto fail = [&](text::Message message) -> std::optional<std::filesystem::path> {
        if (error) {
            *error = std::move(message);
        }
        return std::nullopt;
    };
    std::error_code code;
    if (!std::filesystem::is_regular_file(file, code)) {
        return fail(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not found"),
                                  io::utf8FromPath(file)));
    }
    if (isCopiedTable(file, project)) {
        return file;
    }
    const std::filesystem::path folder = vpxTablesFolder(project);
    std::filesystem::create_directories(folder, code);
    // The tables folder ignores itself for git, whether a save made it yet or not.
    const std::filesystem::path tables = tablesFolder(project);
    if (!std::filesystem::exists(tables / ".gitignore", code)) {
        io::writeTextFile(tables / ".gitignore",
                          "# Local files of the PPUC config tool: tables, backglasses, packs, "
                          "music.\n*\n");
    }
    const std::uintmax_t size = std::filesystem::file_size(file, code);
    const std::filesystem::path stem = file.stem();
    const std::filesystem::path extension = file.extension();
    std::filesystem::path target = folder / file.filename();
    for (int n = 2; std::filesystem::exists(target, code); ++n) {
        std::error_code sizeCode;
        if (std::filesystem::file_size(target, sizeCode) == size && !sizeCode) {
            return target;
        }
        std::filesystem::path name = stem;
        name += " (" + std::to_string(n) + ")";
        name += extension;
        target = folder / name;
    }
    std::filesystem::path temporary = target;
    temporary += ".copying";
    std::filesystem::copy_file(file, temporary, std::filesystem::copy_options::overwrite_existing,
                               code);
    if (!code) {
        std::filesystem::rename(temporary, target, code);
    }
    if (code) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return fail(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot copy %1 to %2: %3"),
                                  io::utf8FromPath(file), io::utf8FromPath(folder), code.message()));
    }
    return target;
}

std::vector<TableReference> tableReferences(const Game& game,
                                            const std::optional<std::filesystem::path>& project)
{
    std::vector<TableReference> references;
    std::vector<const Component*> components = {&game.game()};
    for (const Component* variant : runtime::variants(game)) {
        components.push_back(variant);
    }
    for (const char* key : kTableFileKeys) {
    for (const Component* component : components) {
        const std::optional<std::filesystem::path> file =
            tableFile(model::textField(component->fields, key), project);
        if (!file) {
            continue;
        }
        TableReference reference;
        reference.id = component->id;
        reference.key = key;
        reference.file = *file;
        std::error_code code;
        reference.found = std::filesystem::is_regular_file(*file, code);
        reference.inProject = project && under(*file, tablesFolder(*project)).has_value();
        references.push_back(std::move(reference));
    }
    }
    return references;
}

std::optional<std::filesystem::path> backglassOf(const Game& game, const std::string& variantId,
                                                 const std::optional<std::filesystem::path>& project)
{
    const Component* variant = game.find(variantId);
    if (!variant) {
        return std::nullopt;
    }
    auto onDisk = [](const std::optional<std::filesystem::path>& file) -> std::optional<std::filesystem::path> {
        std::error_code code;
        return file && std::filesystem::is_regular_file(*file, code) ? file : std::nullopt;
    };
    if (const std::optional<std::filesystem::path> own =
            onDisk(tableFile(model::textField(variant->fields, "directb2s"), project))) {
        return own;
    }
    // A <Table>.directb2s among the variant's own files is its backglass, before the machine's.
    const std::string prefix = runtime::variantFilesPrefix(variantId);
    for (const Asset& asset : game.assets()) {
        if (asset.path.rfind(prefix, 0) == 0 && asset.path.find('/', prefix.size()) == std::string::npos &&
            endsWithNoCase(asset.path, ".directb2s")) {
            return std::nullopt;
        }
    }
    return onDisk(tableFile(model::textField(game.game().fields, "directb2s"), project));
}

TableMove moveTables(const Game& game, const std::optional<std::filesystem::path>& from,
                     const std::filesystem::path& to, bool embed)
{
    TableMove move;
    for (const TableReference& reference : tableReferences(game, from)) {
        std::filesystem::path file = reference.file;
        if (reference.inProject && from) {
            const std::optional<std::filesystem::path> relative = under(file, tablesFolder(*from));
            const std::filesystem::path there = tablesFolder(to) / *relative;
            if (isCopiedTable(file, *from)) {
                // The project's own copy: it goes along.
                std::error_code code;
                if (!std::filesystem::equivalent(file, there, code)) {
                    text::Message error;
                    const std::optional<std::filesystem::path> copied =
                        reference.found ? copyTableIntoProject(file, to, &error) : std::optional<std::filesystem::path>(there);
                    if (!copied) {
                        move.errors.push_back(std::move(error));
                        continue;
                    }
                    file = *copied;
                } else {
                    file = there;
                }
            } else {
                // In a variant's table folder: the save writes it there.
                file = there;
            }
        } else if (embed && reference.found) {
            text::Message error;
            const std::optional<std::filesystem::path> copied = copyTableIntoProject(file, to, &error);
            if (!copied) {
                move.errors.push_back(std::move(error));
                continue;
            }
            file = *copied;
        }
        const std::string value = tableValue(file, to);
        const Component* component = game.find(reference.id);
        if (component && model::textField(component->fields, reference.key) != value) {
            move.values.push_back({reference.id, reference.key, value});
        }
    }
    return move;
}

} // namespace ppucconfig::project
