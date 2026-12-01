#include "project/ProjectFile.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <map>
#include <memory>
#include <set>

#include "io/Json.h"
#include "io/Yaml.h"
#include "io/Utf8Path.h"
#include "io/Zip.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"

namespace ppucconfig::project {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

constexpr const char* kProjectFolder = "project/";
constexpr const char* kTeamFolder = "team/";
constexpr const char* kManifest = "project/manifest.json";
constexpr const char* kGameEntry = "project/game.json";
constexpr const char* kOrderEntry = "project/order.json";
constexpr std::size_t kUuidLength = 36;

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.compare(0, prefix.size(), prefix) == 0;
}

uint64_t bytesHash(const std::string& bytes)
{
    uint64_t hash = 0xcbf29ce484222325ull;
    for (const char c : bytes) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 0x100000001b3ull;
    }
    return hash;
}

std::string hex(uint64_t number)
{
    char text[20];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(number));
    return text;
}

std::optional<uint64_t> fromHex(const std::string& text)
{
    if (text.empty() || text.size() > 16 ||
        !std::all_of(text.begin(), text.end(),
                     [](unsigned char c) { return std::isxdigit(c) != 0; })) {
        return std::nullopt;
    }
    return std::stoull(text, nullptr, 16);
}

int64_t nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void stamp(Component& component, const SaveOptions& options, int64_t time, int& stamped)
{
    const uint64_t hash = model::contentHash(component);
    if (!component.change.revision.empty() && component.change.hash == hash) {
        return;
    }
    component.change.revision = model::newUuid();
    component.change.author = options.author;
    component.change.modifiedMs = time;
    component.change.hash = hash;
    ++stamped;
}

Value componentDocument(const Component& component)
{
    Value document = Value::map();
    document.set("id", Value::string(component.id));
    document.set("kind", Value::string(std::string(model::kindName(component.kind))));
    document.set("revision", Value::string(component.change.revision));
    document.set("author", Value::string(component.change.author));
    document.set("modified", Value::integer(component.change.modifiedMs));
    document.set("hash", Value::string(hex(component.change.hash)));
    document.set("fields", component.fields);
    return document;
}

std::string entryFolder(const Component& component)
{
    return std::string(kProjectFolder) + std::string(model::kindFolder(component.kind)) + "/";
}

std::optional<Component> componentFromDocument(const Value& document, std::string* error)
{
    const Value* kindValue = document.find("kind");
    const std::optional<ComponentKind> kind =
        kindValue ? model::kindFromName(kindValue->text()) : std::nullopt;
    const Value* id = document.find("id");
    if (!kind || !id || id->text().empty()) {
        *error = "a component without a kind or an ID";
        return std::nullopt;
    }
    Component component;
    component.kind = *kind;
    component.id = id->text();
    component.change.revision = model::textField(document, "revision");
    component.change.author = model::textField(document, "author");
    component.change.modifiedMs = model::intField(document, "modified");
    component.change.hash = fromHex(model::textField(document, "hash")).value_or(0);
    if (const Value* fields = document.find("fields"); fields && fields->isMap()) {
        component.fields = *fields;
    }
    return component;
}

// Where the assets come from, each archive opened once.
class AssetSources {
public:
    io::ZipReader* zip(const std::filesystem::path& path)
    {
        auto& reader = m_readers[path];
        if (!reader) {
            reader = std::make_unique<io::ZipReader>(path);
        }
        return reader->isOpen() ? reader.get() : nullptr;
    }
    void closeAll() { m_readers.clear(); }

private:
    std::map<std::filesystem::path, std::unique_ptr<io::ZipReader>> m_readers;
};

OpenResult readProjectPart(io::ZipReader& reader, const std::filesystem::path& path)
{
    OpenResult result;
    auto fail = [&](const std::string& message) {
        result.messages.push_back(path.string() + ": " + message);
        return result;
    };
    const std::optional<std::string> manifestText = reader.read(kManifest);
    io::YamlParseResult manifest = manifestText ? io::parseJson(*manifestText)
                                                : io::YamlParseResult{{}, "unreadable"};
    if (!manifest.error.empty() || !manifest.document.isMap()) {
        return fail("the manifest cannot be read: " + manifest.error);
    }
    if (model::textField(manifest.document, "format") != kProjectFormatName) {
        return fail("not a PPUC config tool project");
    }
    const int64_t version = model::intField(manifest.document, "formatVersion", -1);
    if (version < 1 || version > kProjectFormatVersion) {
        return fail("project format version " + std::to_string(version) +
                    " is newer than this tool reads (" +
                    std::to_string(kProjectFormatVersion) + "); update the tool");
    }

    Game game;
    game.setProjectId(model::textField(manifest.document, "projectId"));

    std::string error;
    const std::optional<std::string> gameText = reader.read(kGameEntry);
    io::YamlParseResult gameDocument = gameText ? io::parseJson(*gameText)
                                                : io::YamlParseResult{{}, "missing"};
    std::optional<Component> gameComponent =
        gameDocument.error.empty() ? componentFromDocument(gameDocument.document, &error)
                                   : std::nullopt;
    if (!gameComponent || gameComponent->kind != ComponentKind::Game) {
        return fail("project/game.json cannot be read" +
                    (gameDocument.error.empty() ? std::string() : ": " + gameDocument.error));
    }
    game.game() = std::move(*gameComponent);

    // Components and their attachments, by ID.
    std::map<std::string, Component> components;
    std::map<std::string, std::map<std::string, std::string>> attachments;
    const std::vector<std::string> names = reader.entryNames();
    for (const std::string& name : names) {
        if (!startsWith(name, kProjectFolder) || name == kManifest || name == kGameEntry ||
            name == kOrderEntry || model::isProjectMedia(name)) {
            continue;
        }
        const std::size_t slash = name.rfind('/');
        const std::string file = name.substr(slash + 1);
        if (file.size() <= kUuidLength + 1 || file[kUuidLength] != '.') {
            result.messages.push_back("an entry the tool does not know was left out: " + name);
            continue;
        }
        const std::string id = file.substr(0, kUuidLength);
        const std::string suffix = file.substr(kUuidLength + 1);
        std::optional<std::string> bytes = reader.read(name);
        if (!bytes) {
            return fail(reader.error());
        }
        if (suffix != "json") {
            attachments[id][suffix] = std::move(*bytes);
            continue;
        }
        io::YamlParseResult parsed = io::parseJson(*bytes);
        std::optional<Component> component =
            parsed.error.empty() ? componentFromDocument(parsed.document, &error) : std::nullopt;
        if (!component) {
            return fail(name + " cannot be read: " +
                        (parsed.error.empty() ? error : parsed.error));
        }
        components.emplace(component->id, std::move(*component));
    }
    for (auto& [id, files] : attachments) {
        const auto it = components.find(id);
        if (it == components.end()) {
            result.messages.push_back("attachments of a component that is not there were left "
                                      "out: " + id);
            continue;
        }
        it->second.attachments = std::move(files);
    }

    // In their order; any the order does not name follow, by ID.
    if (const std::optional<std::string> orderText = reader.read(kOrderEntry)) {
        io::YamlParseResult order = io::parseJson(*orderText);
        if (const Value* ids = order.document.find("components")) {
            for (const Value& id : ids->items()) {
                const auto it = components.find(id.text());
                if (it != components.end()) {
                    game.components().push_back(std::move(it->second));
                    components.erase(it);
                }
            }
        }
    }
    for (auto& [id, component] : components) {
        game.components().push_back(std::move(component));
    }

    // The runtime part: generated files are checked against the manifest; the rest are assets.
    std::set<std::string> generated;
    if (const Value* files = manifest.document.find("generated")) {
        for (const Value::Member& member : files->members()) {
            generated.insert(member.first);
            const std::optional<std::string> bytes = reader.read(member.first);
            const std::optional<uint64_t> expected = fromHex(member.second.text());
            if (bytes && expected && bytesHash(*bytes) != *expected) {
                result.messages.push_back(
                    member.first +
                    " was changed outside the config tool since the last save. The project "
                    "is what counts: saving writes it again from the project.");
            }
        }
    }
    for (const std::string& name : names) {
        if ((startsWith(name, kProjectFolder) && !model::isProjectMedia(name)) ||
            startsWith(name, kTeamFolder) || generated.count(name)) {
            continue;
        }
        model::Asset asset;
        asset.path = name;
        asset.sourceZip = path;
        asset.sourceEntry = name;
        game.assets().push_back(std::move(asset));
    }

    result.game = std::move(game);
    return result;
}

// Writes the runtime part into a zip: the generated files and the assets.
// The project's own media (model::isProjectMedia()) only with `projectMedia`: a project file has
// them, an export does not.
bool writeRuntimeEntries(io::ZipWriter& writer, const runtime::RuntimePart& part,
                         const Game& game, AssetSources& sources, std::string* error,
                         std::vector<std::string>* issues, bool projectMedia)
{
    std::set<std::string> written;
    for (const runtime::GeneratedFile& file : part.files) {
        if (!writer.add(file.path, file.bytes)) {
            *error = writer.error();
            return false;
        }
        written.insert(file.path);
    }
    std::vector<const model::Asset*> assets;
    for (const model::Asset& asset : game.assets()) {
        assets.push_back(&asset);
    }
    std::sort(assets.begin(), assets.end(),
              [](const model::Asset* a, const model::Asset* b) { return a->path < b->path; });
    for (const model::Asset* asset : assets) {
        const bool media = model::isProjectMedia(asset->path);
        if (media && !projectMedia) {
            continue;
        }
        if (!io::zipEntryIsSafe(asset->path) || (startsWith(asset->path, kProjectFolder) && !media) ||
            startsWith(asset->path, kTeamFolder) || !written.insert(asset->path).second) {
            issues->push_back("asset " + asset->path +
                              " was left out: its name is taken or not allowed");
            continue;
        }
        bool ok = false;
        if (asset->bytes) {
            ok = writer.add(asset->path, *asset->bytes);
        } else if (!asset->sourceZip.empty()) {
            io::ZipReader* source = sources.zip(asset->sourceZip);
            ok = source && writer.copyFrom(*source, asset->sourceEntry, asset->path);
        } else {
            ok = writer.addFile(asset->path, asset->sourceFile);
        }
        if (!ok) {
            *error = writer.error().empty() ? "cannot read asset " + asset->path : writer.error();
            return false;
        }
    }
    return true;
}

} // namespace

bool hasProjectExtension(const std::filesystem::path& path)
{
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == kProjectExtension;
}

SaveResult saveProject(Game& game, const std::filesystem::path& path, const SaveOptions& options)
{
    SaveResult result;
    const int64_t time = options.nowMs != 0 ? options.nowMs : nowMs();
    stamp(game.game(), options, time, result.stamped);
    for (Component& component : game.components()) {
        stamp(component, options, time, result.stamped);
    }

    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    result.issues = part.issues;

    std::filesystem::path temporary = path;
    temporary += ".saving";
    AssetSources sources;
    {
        io::ZipWriter writer(temporary);
        if (!writer.isOpen()) {
            result.error = writer.error();
            return result;
        }
        if (!writeRuntimeEntries(writer, part, game, sources, &result.error, &result.issues,
                                 true)) {
            return result;
        }

        Value manifest = Value::map();
        manifest.set("format", Value::string(kProjectFormatName));
        manifest.set("formatVersion", Value::integer(kProjectFormatVersion));
        manifest.set("toolVersion", Value::string(options.toolVersion));
        manifest.set("projectId", Value::string(game.projectId()));
        Value generated = Value::map();
        for (const runtime::GeneratedFile& file : part.files) {
            generated.set(file.path, Value::string(hex(bytesHash(file.bytes))));
        }
        manifest.set("generated", std::move(generated));

        Value order = Value::map();
        Value ids = Value::list();
        for (const Component& component : game.components()) {
            ids.push(Value::string(component.id));
        }
        order.set("components", std::move(ids));

        std::vector<std::pair<std::string, std::string>> entries = {
            {kManifest, io::writeJson(manifest)},
            {kGameEntry, io::writeJson(componentDocument(game.game()))},
            {kOrderEntry, io::writeJson(order)},
        };
        for (const Component& component : game.components()) {
            const std::string base = entryFolder(component) + component.id;
            entries.emplace_back(base + ".json", io::writeJson(componentDocument(component)));
            for (const auto& [name, bytes] : component.attachments) {
                entries.emplace_back(base + "." + name, bytes);
            }
        }
        for (const auto& [name, bytes] : entries) {
            if (!writer.add(name, bytes)) {
                result.error = writer.error();
                return result;
            }
        }
        if (!writer.finish()) {
            result.error = writer.error();
            return result;
        }
    }
    // Every asset source is closed before the file it may have come from is replaced.
    sources.closeAll();
    std::error_code code;
    std::filesystem::rename(temporary, path, code);
    if (code) {
        std::filesystem::remove(temporary, code);
        result.error = "cannot replace " + path.string();
        return result;
    }
    for (model::Asset& asset : game.assets()) {
        asset.sourceZip = path;
        asset.sourceEntry = asset.path;
        asset.sourceFile.clear();
        asset.bytes.reset();
    }
    result.ok = true;
    return result;
}

OpenResult openProject(const std::filesystem::path& path)
{
    std::error_code code;
    if (std::filesystem::is_directory(path, code)) {
        runtime::ImportResult imported = runtime::importGameFolder(path);
        return {std::move(imported.game), std::move(imported.messages), true};
    }
    io::ZipReader reader(path);
    if (!reader.isOpen()) {
        return {std::nullopt, {reader.error()}, false};
    }
    if (reader.contains(kManifest)) {
        return readProjectPart(reader, path);
    }
    runtime::ImportResult imported = runtime::importZippedGameFolder(path);
    return {std::move(imported.game), std::move(imported.messages), true};
}

ExportResult exportForDistribution(const Game& game, const std::filesystem::path& target)
{
    ExportResult result;
    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    result.issues = part.issues;
    AssetSources sources;

    std::string extension = target.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extension == ".zip") {
        std::filesystem::path temporary = target;
        temporary += ".saving";
        {
            io::ZipWriter writer(temporary);
            if (!writer.isOpen() ||
                !writeRuntimeEntries(writer, part, game, sources, &result.error,
                                     &result.issues, false) ||
                !writer.finish()) {
                if (result.error.empty()) {
                    result.error = writer.error();
                }
                return result;
            }
        }
        sources.closeAll();
        std::error_code code;
        std::filesystem::rename(temporary, target, code);
        if (code) {
            result.error = "cannot replace " + target.string();
            return result;
        }
        result.ok = true;
        return result;
    }

    std::error_code code;
    std::filesystem::create_directories(target, code);
    if (code) {
        result.error = "cannot create " + target.string();
        return result;
    }
    // rules/ holds what the project generates and nothing else: a rule removed from the project
    // must not stay behind and run.
    const std::filesystem::path rules = target / runtime::kRulesFolder;
    if (std::filesystem::is_directory(rules, code)) {
        for (const auto& entry : std::filesystem::directory_iterator(rules, code)) {
            if (entry.is_regular_file() && entry.path().extension() == ".lua") {
                std::filesystem::remove(entry.path(), code);
            }
        }
    }
    auto prepare = [&](const std::string& name) -> std::optional<std::filesystem::path> {
        if (!io::zipEntryIsSafe(name)) {
            result.issues.push_back(name + " was left out: its name is not allowed");
            return std::nullopt;
        }
        const std::filesystem::path file = target / io::pathFromUtf8(name);
        std::filesystem::create_directories(file.parent_path(), code);
        return file;
    };
    for (const runtime::GeneratedFile& generated : part.files) {
        if (const std::optional<std::filesystem::path> file = prepare(generated.path)) {
            std::string error;
            if (!io::writeTextFile(*file, generated.bytes, &error)) {
                result.error = error;
                return result;
            }
        }
    }
    for (const model::Asset& asset : game.assets()) {
        if (model::isProjectMedia(asset.path)) {
            continue;
        }
        const std::optional<std::filesystem::path> file = prepare(asset.path);
        if (!file) {
            continue;
        }
        bool ok = false;
        if (asset.bytes) {
            ok = io::writeTextFile(*file, *asset.bytes);
        } else if (!asset.sourceZip.empty()) {
            io::ZipReader* source = sources.zip(asset.sourceZip);
            ok = source && source->extractTo(asset.sourceEntry, *file);
        } else {
            ok = std::filesystem::copy_file(asset.sourceFile, *file,
                                            std::filesystem::copy_options::overwrite_existing,
                                            code);
        }
        if (!ok) {
            result.error = "cannot write " + file->string();
            return result;
        }
    }
    result.ok = true;
    return result;
}

std::optional<std::string> readAsset(const model::Asset& asset)
{
    if (asset.bytes) {
        return *asset.bytes;
    }
    if (!asset.sourceZip.empty()) {
        io::ZipReader reader(asset.sourceZip);
        return reader.isOpen() ? reader.read(asset.sourceEntry) : std::nullopt;
    }
    return io::readTextFile(asset.sourceFile);
}

} // namespace ppucconfig::project
