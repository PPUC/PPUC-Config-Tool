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
#include "project/TableFolder.h"
#include "runtime/GameFolderImport.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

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

std::optional<Component> componentFromDocument(const Value& document, text::Message* error)
{
    const Value* kindValue = document.find("kind");
    const std::optional<ComponentKind> kind =
        kindValue ? model::kindFromName(kindValue->text()) : std::nullopt;
    const Value* id = document.find("id");
    if (!kind || !id || id->text().empty()) {
        *error = text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "a component without a kind or an ID"));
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

// What a project is read from: its project file, or its project folder.
class EntrySource {
public:
    virtual ~EntrySource() = default;
    [[nodiscard]] virtual std::vector<std::string> entryNames() const = 0;
    [[nodiscard]] virtual std::optional<std::string> read(const std::string& name) = 0;
    // An entry as an asset: where it is copied from when the project is saved or exported.
    [[nodiscard]] virtual model::Asset asset(const std::string& name) const = 0;
    [[nodiscard]] virtual std::string error() const = 0;
};

class ZipEntrySource final : public EntrySource {
public:
    explicit ZipEntrySource(io::ZipReader& reader)
        : m_reader(reader)
    {
    }
    std::vector<std::string> entryNames() const override { return m_reader.entryNames(); }
    std::optional<std::string> read(const std::string& name) override
    {
        return m_reader.read(name);
    }
    model::Asset asset(const std::string& name) const override
    {
        model::Asset asset;
        asset.path = name;
        asset.sourceZip = m_reader.path();
        asset.sourceEntry = name;
        return asset;
    }
    std::string error() const override { return m_reader.error(); }

private:
    io::ZipReader& m_reader;
};

// A project folder: the project file's entries as files. Hidden files and folders (.git) are
// not the project's.
class FolderEntrySource final : public EntrySource {
public:
    explicit FolderEntrySource(std::filesystem::path root)
        : m_root(std::move(root))
    {
        std::error_code code;
        auto it = std::filesystem::recursive_directory_iterator(
            m_root, std::filesystem::directory_options::skip_permission_denied, code);
        for (; !code && it != std::filesystem::recursive_directory_iterator(); it.increment(code)) {
            const std::string name = io::utf8FromPath(it->path().filename());
            if (!name.empty() && name.front() == '.') {
                if (it->is_directory(code)) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (it->is_regular_file(code)) {
                m_names.push_back(io::utf8FromPath(it->path().lexically_relative(m_root)));
            }
        }
        std::sort(m_names.begin(), m_names.end());
    }
    std::vector<std::string> entryNames() const override { return m_names; }
    std::optional<std::string> read(const std::string& name) override
    {
        std::optional<std::string> bytes = io::readTextFile(m_root / io::pathFromUtf8(name));
        if (!bytes) {
            m_error = "cannot read " + name;
        }
        return bytes;
    }
    model::Asset asset(const std::string& name) const override
    {
        model::Asset asset;
        asset.path = name;
        asset.sourceFile = m_root / io::pathFromUtf8(name);
        return asset;
    }
    std::string error() const override { return m_error; }

private:
    std::filesystem::path m_root;
    std::vector<std::string> m_names;
    std::string m_error;
};

// What a project or an export is written into: a zip, or a project folder. Remembers what it
// wrote.
class EntrySink {
public:
    virtual ~EntrySink() = default;
    [[nodiscard]] bool add(const std::string& name, const std::string& bytes)
    {
        const bool ok = addBytes(name, bytes);
        if (ok) {
            m_written.insert(name);
        }
        return ok;
    }
    [[nodiscard]] bool addAsset(const model::Asset& asset, AssetSources& sources)
    {
        const bool ok = copyAsset(asset, sources);
        if (ok) {
            m_written.insert(asset.path);
        }
        return ok;
    }
    [[nodiscard]] const std::set<std::string>& written() const { return m_written; }
    [[nodiscard]] virtual std::string error() const = 0;

protected:
    virtual bool addBytes(const std::string& name, const std::string& bytes) = 0;
    virtual bool copyAsset(const model::Asset& asset, AssetSources& sources) = 0;

private:
    std::set<std::string> m_written;
};

class ZipEntrySink final : public EntrySink {
public:
    explicit ZipEntrySink(io::ZipWriter& writer)
        : m_writer(writer)
    {
    }
    std::string error() const override { return m_writer.error(); }

protected:
    bool addBytes(const std::string& name, const std::string& bytes) override
    {
        return m_writer.add(name, bytes);
    }
    bool copyAsset(const model::Asset& asset, AssetSources& sources) override
    {
        if (asset.bytes) {
            return m_writer.add(asset.path, *asset.bytes);
        }
        if (!asset.sourceZip.empty()) {
            io::ZipReader* source = sources.zip(asset.sourceZip);
            return source && m_writer.copyFrom(*source, asset.sourceEntry, asset.path);
        }
        return m_writer.addFile(asset.path, asset.sourceFile);
    }

private:
    io::ZipWriter& m_writer;
};

// Writes each file through a temporary file beside it. A file that would not change is left
// as it is, and so is an asset that is the file itself.
class FolderEntrySink final : public EntrySink {
public:
    explicit FolderEntrySink(std::filesystem::path root)
        : m_root(std::move(root))
    {
    }
    std::string error() const override { return m_error; }

protected:
    bool addBytes(const std::string& name, const std::string& bytes) override
    {
        const std::optional<std::filesystem::path> file = target(name);
        if (!file) {
            return false;
        }
        if (const std::optional<std::string> old = io::readTextFile(*file); old && *old == bytes) {
            return true;
        }
        return replace(*file, [&](const std::filesystem::path& temporary) {
            return io::writeTextFile(temporary, bytes);
        });
    }
    bool copyAsset(const model::Asset& asset, AssetSources& sources) override
    {
        const std::optional<std::filesystem::path> file = target(asset.path);
        if (!file) {
            return false;
        }
        std::error_code code;
        if (!asset.bytes && asset.sourceZip.empty() && std::filesystem::exists(*file, code) &&
            std::filesystem::equivalent(asset.sourceFile, *file, code)) {
            return true;
        }
        return replace(*file, [&](const std::filesystem::path& temporary) {
            if (asset.bytes) {
                return io::writeTextFile(temporary, *asset.bytes);
            }
            if (!asset.sourceZip.empty()) {
                io::ZipReader* source = sources.zip(asset.sourceZip);
                return source != nullptr && source->extractTo(asset.sourceEntry, temporary);
            }
            std::error_code copyCode;
            return std::filesystem::copy_file(asset.sourceFile, temporary,
                                              std::filesystem::copy_options::overwrite_existing,
                                              copyCode);
        });
    }

private:
    std::optional<std::filesystem::path> target(const std::string& name)
    {
        if (!io::zipEntryIsSafe(name)) {
            m_error = "not allowed: " + name;
            return std::nullopt;
        }
        const std::filesystem::path file = m_root / io::pathFromUtf8(name);
        std::error_code code;
        std::filesystem::create_directories(file.parent_path(), code);
        if (code) {
            m_error = "cannot create " + io::utf8FromPath(file.parent_path());
            return std::nullopt;
        }
        return file;
    }
    template <typename Write> bool replace(const std::filesystem::path& file, Write write)
    {
        std::filesystem::path temporary = file;
        temporary += ".saving";
        std::error_code code;
        if (!write(temporary)) {
            std::filesystem::remove(temporary, code);
            m_error = "cannot write " + io::utf8FromPath(file);
            return false;
        }
        std::filesystem::rename(temporary, file, code);
        if (code) {
            std::filesystem::remove(temporary, code);
            m_error = "cannot replace " + io::utf8FromPath(file);
            return false;
        }
        return true;
    }

    std::filesystem::path m_root;
    std::string m_error;
};

OpenResult readProjectPart(EntrySource& reader, const std::filesystem::path& path)
{
    OpenResult result;
    auto fail = [&](text::Message message) {
        result.add(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1: %2"), path.string(),
                                 std::move(message)));
        return result;
    };
    const std::optional<std::string> manifestText = reader.read(kManifest);
    io::YamlParseResult manifest = manifestText ? io::parseJson(*manifestText)
                                                : io::YamlParseResult{{}, "unreadable"};
    if (!manifest.error.empty() || !manifest.document.isMap()) {
        return fail(
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "the manifest cannot be read: %1"),
                          manifest.error));
    }
    if (model::textField(manifest.document, "format") != kProjectFormatName) {
        return fail(
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "not a PPUC config tool project")));
    }
    const int64_t version = model::intField(manifest.document, "formatVersion", -1);
    if (version < 1 || version > kProjectFormatVersion) {
        return fail(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core",
                              "project format version %1 is newer than this tool reads "
                              "(%2); update the tool"),
            version, kProjectFormatVersion));
    }

    Game game;
    game.setProjectId(model::textField(manifest.document, "projectId"));

    text::Message error;
    const std::optional<std::string> gameText = reader.read(kGameEntry);
    io::YamlParseResult gameDocument = gameText ? io::parseJson(*gameText)
                                                : io::YamlParseResult{{}, "missing"};
    std::optional<Component> gameComponent =
        gameDocument.error.empty() ? componentFromDocument(gameDocument.document, &error)
                                   : std::nullopt;
    if (!gameComponent || gameComponent->kind != ComponentKind::Game) {
        return fail(
            gameDocument.error.empty()
                ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 cannot be read"),
                                kGameEntry)
                : text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 cannot be read: %2"),
                                kGameEntry, gameDocument.error));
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
            result.add(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "an entry the tool does not know was left out: %1"),
                              name));
            continue;
        }
        const std::string id = file.substr(0, kUuidLength);
        const std::string suffix = file.substr(kUuidLength + 1);
        std::optional<std::string> bytes = reader.read(name);
        if (!bytes) {
            return fail(text::literal(reader.error()));
        }
        if (suffix != "json") {
            attachments[id][suffix] = std::move(*bytes);
            continue;
        }
        io::YamlParseResult parsed = io::parseJson(*bytes);
        std::optional<Component> component =
            parsed.error.empty() ? componentFromDocument(parsed.document, &error) : std::nullopt;
        if (!component) {
            return fail(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 cannot be read: %2"), name,
                              parsed.error.empty() ? error : text::literal(parsed.error)));
        }
        components.emplace(component->id, std::move(*component));
    }
    for (auto& [id, files] : attachments) {
        const auto it = components.find(id);
        if (it == components.end()) {
            result.add(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "attachments of a component that is not there were left out: %1"),
                id));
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
                result.add(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "%1 was changed outside the config tool since the "
                                      "last save. The project is what counts: saving "
                                      "writes it again from the project."),
                    member.first));
            }
        }
    }
    // The files it wrote, when the save said so: a project folder may hold other files too
    // (a repository's README, its tools), which are not the project's. What is in the project's
    // own media folder is the project's, also when it was put there by hand or by a script.
    std::optional<std::set<std::string>> listed;
    if (const Value* entries = manifest.document.find("entries"); entries && entries->isList()) {
        listed.emplace();
        for (const Value& entry : entries->items()) {
            listed->insert(entry.text());
        }
    }
    for (const std::string& name : names) {
        if ((startsWith(name, kProjectFolder) && !model::isProjectMedia(name)) ||
            startsWith(name, kTeamFolder) || generated.count(name) ||
            (listed && !listed->count(name) && !model::isProjectMedia(name))) {
            continue;
        }
        game.assets().push_back(reader.asset(name));
    }

    // A project file from before variants: its game becomes a machine with one variant.
    runtime::ensureVariant(game);
    // Path settings of older layouts: the PPUC package's folders say where the files are.
    for (text::Message& message : runtime::dropObsoleteIniKeys(game, &result.changed)) {
        result.add(std::move(message));
    }
    // The game folder holds the default variant's own files at their place too; they are the
    // variant's (project/media/variants/), not the machine's.
    if (const Component* variant = runtime::defaultVariant(game)) {
        const std::string own = runtime::variantFilesPrefix(variant->id);
        std::set<std::string> owned;
        for (const model::Asset& asset : game.assets()) {
            if (startsWith(asset.path, own)) {
                owned.insert(asset.path.substr(own.size()));
            }
        }
        auto& assets = game.assets();
        assets.erase(std::remove_if(assets.begin(), assets.end(),
                                    [&](const model::Asset& asset) {
                                        return !model::isProjectMedia(asset.path) &&
                                               owned.count(asset.path);
                                    }),
                     assets.end());
    }
    result.game = std::move(game);
    return result;
}

// Whether an asset is a local file (project/TableFolder.h): the machine's at its game folder
// path, or a variant's under its folder of project media.
bool isLocalAsset(const std::string& path)
{
    const std::string variants = runtime::kVariantFilesFolder;
    if (startsWith(path, variants)) {
        const std::size_t slash = path.find('/', variants.size());
        return slash != std::string::npos && isLocalFile(path.substr(slash + 1));
    }
    return !model::isProjectMedia(path) && isLocalFile(path);
}

// Counts the steps of a save and tells SaveOptions::progress of each.
class SaveSteps {
public:
    SaveSteps(const SaveOptions& options, int total) : m_report(options.progress), m_total(total)
    {
    }

    // The next step begins: reported with the steps finished before it.
    void begin(text::Message step)
    {
        if (m_report) {
            m_report({std::min(m_done, m_total), m_total, std::move(step)});
        }
        ++m_done;
    }

    // All is written.
    void finish()
    {
        m_done = m_total;
        if (m_report) {
            m_report({m_total, m_total, {}});
        }
    }

private:
    const std::function<void(const SaveProgress&)>& m_report;
    int m_total;
    int m_done = 0;
};

// The assets the runtime part of a zip holds, in the order they are written.
// The project's own media (model::isProjectMedia()) only with `projectMedia`: a project file has
// them, an export does not.
// Local files only without `localElsewhere`: a project folder keeps them in its tables/.
struct RuntimeAssets {
    // A project with variants: the game folder of its default variant (its own files at their
    // place), and every project medium, the variants' files among them.
    std::vector<model::Asset> resolved;
    std::vector<const model::Asset*> list;
};

RuntimeAssets runtimeAssets(const Game& game, bool projectMedia, bool localElsewhere)
{
    RuntimeAssets result;
    const bool hasVariants = !runtime::variants(game).empty();
    if (projectMedia && hasVariants) {
        const Game resolved = runtime::resolveDefault(game);
        for (const model::Asset& asset : resolved.assets()) {
            if (!model::isProjectMedia(asset.path)) {
                result.resolved.push_back(asset);
            }
        }
        for (const model::Asset& asset : game.assets()) {
            if (model::isProjectMedia(asset.path)) {
                result.resolved.push_back(asset);
            }
        }
    }
    for (const model::Asset& asset :
         result.resolved.empty() && !hasVariants ? game.assets() : result.resolved) {
        const bool media = model::isProjectMedia(asset.path);
        if ((media && !projectMedia) || (localElsewhere && isLocalAsset(asset.path)) ||
            (!projectMedia && isAuthoringFile(asset.path))) {
            continue;
        }
        result.list.push_back(&asset);
    }
    std::sort(result.list.begin(), result.list.end(),
              [](const model::Asset* a, const model::Asset* b) { return a->path < b->path; });
    return result;
}

// Writes the runtime part into a zip: the generated files and the assets (runtimeAssets()).
// `Result` is a SaveResult or an ExportResult: its error and issues are set. With `steps`, the
// generated files are one step and every asset one more.
template <typename Result>
bool writeRuntimeEntries(EntrySink& writer, const runtime::RuntimePart& part,
                         const RuntimeAssets& assets, AssetSources& sources, Result& result,
                         SaveSteps* steps = nullptr)
{
    if (steps) {
        steps->begin(text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                     "Writing the generated configuration")));
    }
    std::set<std::string> written;
    for (const runtime::GeneratedFile& file : part.files) {
        if (!writer.add(file.path, file.bytes)) {
            result.setError(text::literal(writer.error()));
            return false;
        }
        written.insert(file.path);
    }
    for (const model::Asset* asset : assets.list) {
        if (steps) {
            steps->begin(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Writing %1"), asset->path));
        }
        const bool media = model::isProjectMedia(asset->path);
        if (!io::zipEntryIsSafe(asset->path) || (startsWith(asset->path, kProjectFolder) && !media) ||
            startsWith(asset->path, kTeamFolder) || !written.insert(asset->path).second) {
            result.addIssue(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "asset %1 was left out: its name is taken or not allowed"),
                asset->path));
            continue;
        }
        if (!writer.addAsset(*asset, sources)) {
            result.setError(
                writer.error().empty()
                    ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot read asset %1"),
                                    asset->path)
                    : text::literal(writer.error()));
            return false;
        }
    }
    return true;
}

// The error and issues of a save or an export, kept in English and as messages.
template <typename Result> void setResultError(Result& result, text::Message message)
{
    result.error = text::render(message);
    result.errorText = std::move(message);
}

template <typename Result> void addResultIssue(Result& result, text::Message message)
{
    text::add(result.issues, result.issueTexts, std::move(message));
}

} // namespace

void SaveResult::setError(text::Message message)
{
    setResultError(*this, std::move(message));
}

void SaveResult::addIssue(text::Message message)
{
    addResultIssue(*this, std::move(message));
}

void ExportResult::setError(text::Message message)
{
    setResultError(*this, std::move(message));
}

void ExportResult::addIssue(text::Message message)
{
    addResultIssue(*this, std::move(message));
}

std::optional<std::filesystem::path> projectFolderIn(const std::filesystem::path& folder)
{
    std::error_code code;
    if (std::filesystem::is_regular_file(folder / kManifest, code)) {
        return folder;
    }
    std::optional<std::filesystem::path> found;
    for (const auto& entry : std::filesystem::directory_iterator(folder, code)) {
        if (entry.is_directory(code) &&
            std::filesystem::is_regular_file(entry.path() / kManifest, code)) {
            if (found) {
                return std::nullopt;
            }
            found = entry.path();
        }
    }
    return found;
}

bool hasProjectExtension(const std::filesystem::path& path)
{
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == kProjectExtension;
}

namespace {

bool copyAssetFileFrom(const model::Asset& asset, const std::filesystem::path& file,
                       AssetSources* sources)
{
    std::error_code code;
    const bool fromFile = !asset.bytes && asset.sourceZip.empty();
    if (fromFile && std::filesystem::exists(file, code)) {
        // The file itself; or a copy made before, of the same size and time: not copied again.
        // A second name of the source (a hard link an older version made) is replaced by a copy.
        if (std::filesystem::weakly_canonical(asset.sourceFile, code) ==
            std::filesystem::weakly_canonical(file, code)) {
            return true;
        }
        std::error_code a;
        std::error_code b;
        if (!std::filesystem::equivalent(asset.sourceFile, file, code) &&
            std::filesystem::file_size(asset.sourceFile, a) == std::filesystem::file_size(file, b) &&
            !a && !b &&
            std::filesystem::last_write_time(asset.sourceFile, a) ==
                std::filesystem::last_write_time(file, b) &&
            !a && !b) {
            return true;
        }
    }
    std::filesystem::create_directories(file.parent_path(), code);
    std::filesystem::path temporary = file;
    temporary += ".saving";
    std::filesystem::remove(temporary, code);
    bool ok = false;
    if (asset.bytes) {
        ok = io::writeTextFile(temporary, *asset.bytes);
    } else if (!asset.sourceZip.empty()) {
        AssetSources own;
        io::ZipReader* source = (sources ? *sources : own).zip(asset.sourceZip);
        ok = source && source->extractTo(asset.sourceEntry, temporary);
    } else {
        ok = std::filesystem::copy_file(asset.sourceFile, temporary,
                                        std::filesystem::copy_options::overwrite_existing, code);
        // With the source's time, by which the next save knows the copy is current.
        if (ok) {
            std::error_code time;
            std::filesystem::last_write_time(
                temporary, std::filesystem::last_write_time(asset.sourceFile, time), time);
        }
    }
    if (ok) {
        std::filesystem::rename(temporary, file, code);
        ok = !code;
    }
    if (!ok) {
        std::filesystem::remove(temporary, code);
    }
    return ok;
}

} // namespace

bool copyAssetFile(const model::Asset& asset, const std::filesystem::path& file)
{
    return copyAssetFileFrom(asset, file, nullptr);
}

namespace {

// The project part's entries: the game, the order, a file per component and its attachments.
std::vector<std::pair<std::string, std::string>> projectEntries(const Game& game)
{
    Value order = Value::map();
    Value ids = Value::list();
    for (const Component& component : game.components()) {
        ids.push(Value::string(component.id));
    }
    order.set("components", std::move(ids));

    std::vector<std::pair<std::string, std::string>> entries = {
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
    return entries;
}

// The manifest, written last: it lists the generated files with their hashes, and every entry
// written, by which a project folder knows its own files from the rest.
std::string manifestEntry(const Game& game, const runtime::RuntimePart& part,
                          const SaveOptions& options, const std::set<std::string>& written)
{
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
    Value entries = Value::list();
    for (const std::string& name : written) {
        entries.push(Value::string(name));
    }
    manifest.set("entries", std::move(entries));
    return io::writeJson(manifest);
}

// The steps of writeProject(): the generated files, every asset, the components, the manifest.
int projectSteps(const RuntimeAssets& assets)
{
    return static_cast<int>(assets.list.size()) + 3;
}

template <typename Write>
bool writeProject(EntrySink& sink, Game& game, const runtime::RuntimePart& part,
                  const RuntimeAssets& assets, const SaveOptions& options, AssetSources& sources,
                  SaveResult& result, SaveSteps& steps, Write finish)
{
    if (!writeRuntimeEntries(sink, part, assets, sources, result, &steps)) {
        return false;
    }
    steps.begin(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Writing the components")));
    for (const auto& [name, bytes] : projectEntries(game)) {
        if (!sink.add(name, bytes)) {
            result.setError(text::literal(sink.error()));
            return false;
        }
    }
    steps.begin(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Writing the manifest")));
    if (!sink.add(kManifest, manifestEntry(game, part, options, sink.written())) || !finish()) {
        result.setError(text::literal(sink.error()));
        return false;
    }
    return true;
}

// What a project folder's last save wrote: its manifest's list, or, from a project file
// unpacked by hand, the project part and the generated files.
std::set<std::string> folderEntries(const std::filesystem::path& folder)
{
    std::set<std::string> entries;
    FolderEntrySource source(folder);
    const std::optional<std::string> text = source.read(kManifest);
    const io::YamlParseResult manifest =
        text ? io::parseJson(*text) : io::YamlParseResult{{}, "missing"};
    if (const Value* listed = manifest.document.find("entries"); listed && listed->isList()) {
        for (const Value& entry : listed->items()) {
            entries.insert(entry.text());
        }
        return entries;
    }
    for (const std::string& name : source.entryNames()) {
        if (startsWith(name, kProjectFolder)) {
            entries.insert(name);
        }
    }
    if (const Value* generated = manifest.document.find("generated")) {
        for (const Value::Member& member : generated->members()) {
            entries.insert(member.first);
        }
    }
    return entries;
}

// The steps of a project folder's save after writeProject(): a table folder per variant, the
// machine's local files and the clean-up (project/TableFolder.h, writeLocalFiles()).
int folderSteps(const Game& game)
{
    return static_cast<int>(runtime::variants(game).size()) + 2;
}

SaveResult saveProjectFolder(Game& game, const std::filesystem::path& folder,
                             const SaveOptions& options, const runtime::RuntimePart& part,
                             const RuntimeAssets& assets, SaveSteps& steps, SaveResult result)
{
    std::error_code code;
    if (std::filesystem::exists(folder, code) && !std::filesystem::is_directory(folder, code)) {
        result.setError(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is a file, not a folder"), folder.string()));
        return result;
    }
    const bool isProject = std::filesystem::exists(folder / io::pathFromUtf8(kManifest), code);
    // Its tables folder alone (VPX tables Save As copied there first) does not make it taken.
    auto foreign = [&folder] {
        const std::string tables = std::string(kTablesFolder) + "/";
        for (const std::string& name : FolderEntrySource(folder).entryNames()) {
            if (name.compare(0, tables.size(), tables) != 0) {
                return true;
            }
        }
        return false;
    };
    if (!isProject && std::filesystem::is_directory(folder, code) && foreign()) {
        result.setError(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core",
                              "%1 holds files but no project: choose an empty folder or a "
                              "project folder"),
            folder.string()));
        return result;
    }
    const std::set<std::string> before = isProject ? folderEntries(folder) : std::set<std::string>();
    std::filesystem::create_directories(folder, code);

    AssetSources sources;
    FolderEntrySink sink(folder);
    if (!writeProject(sink, game, part, assets, options, sources, result, steps,
                      [] { return true; })) {
        return result;
    }
    // The local files into tables/, before the files they may come from are removed below.
    SaveResult local =
        writeLocalFiles(game, folder, [&](text::Message step) { steps.begin(std::move(step)); });
    sources.closeAll();
    for (const text::Message& issue : local.issueTexts) {
        result.addIssue(issue);
    }
    if (!local.ok) {
        result.setError(local.errorText);
        return result;
    }

    // What the project no longer has: a removed component, rule or file.
    for (const std::string& name : before) {
        if (sink.written().count(name) || !io::zipEntryIsSafe(name)) {
            continue;
        }
        std::filesystem::path file = folder / io::pathFromUtf8(name);
        std::filesystem::remove(file, code);
        for (file = file.parent_path(); file != folder && std::filesystem::is_empty(file, code);
             file = file.parent_path()) {
            std::filesystem::remove(file, code);
        }
    }
    for (model::Asset& asset : game.assets()) {
        if (isLocalAsset(asset.path)) {
            continue;
        }
        asset.sourceFile = folder / io::pathFromUtf8(asset.path);
        asset.sourceZip.clear();
        asset.sourceEntry.clear();
        asset.bytes.reset();
    }
    steps.finish();
    result.ok = true;
    return result;
}

} // namespace

SaveResult saveProject(Game& game, const std::filesystem::path& path, const SaveOptions& options)
{
    SaveResult result;
    const int64_t time = options.nowMs != 0 ? options.nowMs : nowMs();
    stamp(game.game(), options, time, result.stamped);
    for (Component& component : game.components()) {
        stamp(component, options, time, result.stamped);
    }

    // Every step is counted before the first: the generation, writeProject()'s, and a project
    // folder's table folders or a project file's replacement.
    const bool folder = !hasProjectExtension(path);
    const RuntimeAssets assets = runtimeAssets(game, true, folder);
    SaveSteps steps(options, 1 + projectSteps(assets) + (folder ? folderSteps(game) : 1));

    steps.begin(text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "Generating the configuration and the rules")));
    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    result.issues = part.issues;
    result.issueTexts = part.issueTexts;

    if (folder) {
        return saveProjectFolder(game, path, options, part, assets, steps, std::move(result));
    }

    std::filesystem::path temporary = path;
    temporary += ".saving";
    AssetSources sources;
    {
        io::ZipWriter writer(temporary);
        if (!writer.isOpen()) {
            result.setError(text::literal(writer.error()));
            return result;
        }
        ZipEntrySink sink(writer);
        if (!writeProject(sink, game, part, assets, options, sources, result, steps,
                          [&] { return writer.finish(); })) {
            return result;
        }
    }
    // Every asset source is closed before the file it may have come from is replaced.
    sources.closeAll();
    steps.begin(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Replacing %1"),
                              io::utf8FromPath(path.filename())));
    std::error_code code;
    std::filesystem::rename(temporary, path, code);
    if (code) {
        std::filesystem::remove(temporary, code);
        result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot replace %1"),
                                      path.string()));
        return result;
    }
    for (model::Asset& asset : game.assets()) {
        asset.sourceZip = path;
        asset.sourceEntry = asset.path;
        asset.sourceFile.clear();
        asset.bytes.reset();
    }
    steps.finish();
    result.ok = true;
    return result;
}

OpenResult openProject(const std::filesystem::path& path)
{
    std::error_code code;
    if (std::filesystem::is_directory(path, code) &&
        std::filesystem::exists(path / io::pathFromUtf8(kManifest), code)) {
        FolderEntrySource source(path);
        OpenResult result = readProjectPart(source, path);
        if (result.game) {
            readLocalFiles(*result.game, path);
        }
        return result;
    }
    if (std::filesystem::is_directory(path, code)) {
        runtime::ImportResult imported = runtime::importGameFolder(path);
        return {std::move(imported.game), std::move(imported.messages), true,
                std::move(imported.messageTexts)};
    }
    io::ZipReader reader(path);
    if (!reader.isOpen()) {
        OpenResult result;
        result.add(text::literal(reader.error()));
        return result;
    }
    if (reader.contains(kManifest)) {
        ZipEntrySource source(reader);
        return readProjectPart(source, path);
    }
    runtime::ImportResult imported = runtime::importZippedGameFolder(path);
    return {std::move(imported.game), std::move(imported.messages), true,
            std::move(imported.messageTexts)};
}

bool isAuthoringFile(const std::string& path)
{
    const std::size_t dot = path.rfind('.');
    if (dot == std::string::npos || path.find('/', dot) != std::string::npos) {
        return false;
    }
    std::string extension = path.substr(dot + 1);
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    static const std::set<std::string> authoring = {
        // Scripts: ppuc plays Lua, nothing else.
        "py", "pyc", "sh", "bash", "zsh", "command", "bat", "cmd", "ps1", "pl", "rb",
        // Spreadsheets and documents to work from.
        "xlsx", "xls", "ods", "numbers", "docx", "odt",
        // Sources of pictures, sounds and videos.
        "psd", "xcf", "kra", "afphoto", "afdesign", "ai", "blend", "aup3", "prproj"};
    return authoring.count(extension) > 0;
}

void removeAuthoringFiles(const std::filesystem::path& gameFolder)
{
    std::error_code code;
    std::vector<std::filesystem::path> stale;
    auto it = std::filesystem::recursive_directory_iterator(
        gameFolder, std::filesystem::directory_options::skip_permission_denied, code);
    for (; !code && it != std::filesystem::recursive_directory_iterator(); it.increment(code)) {
        if (it->is_regular_file(code) && isAuthoringFile(io::utf8FromPath(it->path().filename()))) {
            stale.push_back(it->path());
        }
    }
    for (const std::filesystem::path& file : stale) {
        std::filesystem::remove(file, code);
    }
}

ExportResult exportForDistribution(const Game& game, const std::filesystem::path& target,
                                   std::vector<std::string>* written,
                                   const runtime::PupLayout* pupLayout)
{
    // A project with variants: its default variant's game folder (project/VariantExport.h for
    // another).
    if (!runtime::variants(game).empty()) {
        return exportForDistribution(runtime::resolveDefault(game), target, written, pupLayout);
    }
    ExportResult result;
    const runtime::RuntimePart part = runtime::generateRuntimePart(game);
    result.issues = part.issues;
    result.issueTexts = part.issueTexts;
    AssetSources sources;

    std::string extension = target.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extension == ".zip") {
        std::filesystem::path temporary = target;
        temporary += ".saving";
        {
            io::ZipWriter writer(temporary);
            ZipEntrySink sink(writer);
            if (!writer.isOpen() ||
                !writeRuntimeEntries(sink, part, runtimeAssets(game, false, false), sources,
                                     result) ||
                !writer.finish()) {
                if (result.error.empty()) {
                    result.setError(text::literal(writer.error()));
                }
                return result;
            }
        }
        sources.closeAll();
        std::error_code code;
        std::filesystem::rename(temporary, target, code);
        if (code) {
            result.setError(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "cannot replace %1"), target.string()));
            return result;
        }
        result.ok = true;
        return result;
    }

    std::error_code code;
    std::filesystem::create_directories(target, code);
    if (code) {
        result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot create %1"),
                                      target.string()));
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
            result.addIssue(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "%1 was left out: its name is not allowed"),
                name));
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
                result.setError(text::literal(error));
                return result;
            }
            if (written) {
                written->push_back(generated.path);
            }
        }
    }
    // With the machine's PUP windows the packs are converted for them afterwards, not copied.
    constexpr std::string_view kPupVideos = "pup/pupvideos/";
    std::map<std::string, std::size_t> pupPacks;
    for (const model::Asset& asset : game.assets()) {
        if (model::isProjectMedia(asset.path) || isAuthoringFile(asset.path)) {
            continue;
        }
        if (pupLayout && asset.path.rfind(kPupVideos, 0) == 0) {
            const std::size_t slash = asset.path.find('/', kPupVideos.size());
            if (slash != std::string::npos && io::zipEntryIsSafe(asset.path)) {
                const std::string folder = asset.path.substr(0, slash + 1);
                auto [at, added] = pupPacks.emplace(folder, result.pupPacks.size());
                if (added) {
                    PupPackExport pack;
                    pack.folder = folder;
                    pack.target = target / io::pathFromUtf8(folder.substr(0, slash));
                    result.pupPacks.push_back(std::move(pack));
                }
                result.pupPacks[at->second].assets.push_back(asset);
                continue;
            }
        }
        const std::optional<std::filesystem::path> file = prepare(asset.path);
        if (!file) {
            continue;
        }
        if (!copyAssetFileFrom(asset, *file, &sources)) {
            result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "cannot write %1"),
                                          file->string()));
            return result;
        }
        if (written) {
            written->push_back(asset.path);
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

std::string diskStamp(const std::filesystem::path& path)
{
    std::error_code code;
    std::vector<std::string> lines;
    const auto note = [&](const std::filesystem::path& file, const std::string& name) {
        const auto size = std::filesystem::file_size(file, code);
        const auto time = std::filesystem::last_write_time(file, code);
        if (!code) {
            lines.push_back(name + '|' + std::to_string(size) + '|' +
                            std::to_string(static_cast<long long>(
                                std::chrono::duration_cast<std::chrono::nanoseconds>(
                                    time.time_since_epoch())
                                    .count())));
        }
        code.clear();
    };
    if (std::filesystem::is_regular_file(path, code)) {
        note(path, "");
    } else if (const std::filesystem::path folder = path / "project";
               std::filesystem::is_directory(folder, code)) {
        for (auto it = std::filesystem::recursive_directory_iterator(folder, code);
             !code && it != std::filesystem::recursive_directory_iterator(); it.increment(code)) {
            if (it->is_regular_file(code)) {
                note(it->path(), io::utf8FromPath(it->path().lexically_relative(folder)));
            }
        }
    }
    if (lines.empty()) {
        return {};
    }
    std::sort(lines.begin(), lines.end());
    std::string all;
    for (const std::string& line : lines) {
        all += line;
        all += '\n';
    }
    return std::to_string(lines.size()) + ':' + hex(bytesHash(all));
}

} // namespace ppucconfig::project
