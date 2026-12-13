#include "project/KitAddons.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>
#include <set>

#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

namespace ppucconfig::project {

using model::Asset;
using model::Component;
using model::Game;
using value::Value;

namespace {

constexpr const char* kManifest = "addon.yaml";

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.rfind(prefix, 0) == 0;
}

std::string scalar(const Value& document, std::string_view key)
{
    const Value* value = document.find(key);
    return value && value->isScalar() ? value->text() : std::string();
}

// The manifest's fields; `error` empty when it is an add-on's.
KitAddon readManifest(const std::string& text, text::Message& error)
{
    KitAddon addon;
    const io::YamlParseResult parsed = io::parseYaml(text);
    if (!parsed.error.empty() || !parsed.document.isMap()) {
        error = text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "the add-on's addon.yaml cannot be read: %1"),
            text::literal(parsed.error));
        return addon;
    }
    const Value& document = parsed.document;
    addon.name = scalar(document, "name");
    addon.version = scalar(document, "version");
    addon.title = scalar(document, "title");
    addon.description = scalar(document, "description");
    addon.author = scalar(document, "author");
    addon.license = scalar(document, "license");
    addon.url = scalar(document, "url");
    if (const Value* requires_ = document.find("requires"); requires_ && requires_->isMap()) {
        if (const Value* kit = requires_->find("kit"); kit && kit->isScalar()) {
            addon.requiresKit = kit->toInteger().value_or(0);
        }
    }
    if (!isKitAddonName(addon.name) || addon.version.empty()) {
        error = text::message(QT_TRANSLATE_NOOP(
            "ppucconfig::core",
            "the add-on's addon.yaml needs a name (letters, digits, '-', '_') and a version"));
    }
    return addon;
}

// A file an add-on may carry: a plain relative path, no hidden files.
bool isAddonFile(const std::string& path)
{
    if (path.empty() || !io::zipEntryIsSafe(path)) {
        return false;
    }
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::string part =
            path.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part.empty() || part.front() == '.' || part == "__MACOSX") {
            return false;
        }
        if (slash == std::string::npos) {
            break;
        }
        start = slash + 1;
    }
    return true;
}

// The add-on's files from a folder or a zip: relative path -> bytes. A zip whose files all lie
// in one folder is unwrapped.
std::map<std::string, std::string> readSource(const std::filesystem::path& source,
                                              text::Message& error)
{
    std::map<std::string, std::string> files;
    std::error_code code;
    if (std::filesystem::is_directory(source, code)) {
        for (auto it = std::filesystem::recursive_directory_iterator(source, code);
             !code && it != std::filesystem::recursive_directory_iterator(); it.increment(code)) {
            if (!it->is_regular_file(code)) {
                continue;
            }
            const std::string path =
                io::utf8FromPath(std::filesystem::relative(it->path(), source, code));
            std::string slashed = path;
            std::replace(slashed.begin(), slashed.end(), '\\', '/');
            if (!isAddonFile(slashed)) {
                continue;
            }
            if (std::optional<std::string> bytes = io::readTextFile(it->path())) {
                files[slashed] = std::move(*bytes);
            }
        }
        return files;
    }
    io::ZipReader zip(source);
    if (!zip.isOpen()) {
        error = text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is neither a folder nor a zip archive"),
            text::literal(io::utf8FromPath(source)));
        return files;
    }
    std::vector<std::string> names;
    for (const std::string& name : zip.entryNames()) {
        if (!io::zipEntryIsSafe(name)) {
            error = text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "the archive has an entry that leaves its folder: %1"),
                text::literal(name));
            return {};
        }
        if (isAddonFile(name)) {
            names.push_back(name);
        }
    }
    // One folder around everything: its content is the add-on.
    std::string wrapper;
    if (!names.empty() && std::find(names.begin(), names.end(), kManifest) == names.end()) {
        const std::size_t slash = names.front().find('/');
        wrapper = slash == std::string::npos ? std::string() : names.front().substr(0, slash + 1);
        for (const std::string& name : names) {
            if (wrapper.empty() || !startsWith(name, wrapper)) {
                wrapper.clear();
                break;
            }
        }
    }
    for (const std::string& name : names) {
        if (std::optional<std::string> bytes = zip.read(name)) {
            files[name.substr(wrapper.size())] = std::move(*bytes);
        }
    }
    return files;
}

std::string prefixOf(const std::string& name)
{
    return std::string(kProjectAddonsFolder) + name + "/";
}

} // namespace

bool isKitAddonName(const std::string& name)
{
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_';
    });
}

std::vector<KitAddon> projectKitAddons(const Game& game)
{
    std::map<std::string, std::vector<const Asset*>> byName;
    const std::string folder = kProjectAddonsFolder;
    for (const Asset& asset : game.assets()) {
        if (!startsWith(asset.path, folder)) {
            continue;
        }
        const std::size_t slash = asset.path.find('/', folder.size());
        if (slash == std::string::npos) {
            continue;
        }
        byName[asset.path.substr(folder.size(), slash - folder.size())].push_back(&asset);
    }
    std::vector<KitAddon> addons;
    for (const auto& [name, assets] : byName) {
        KitAddon addon;
        const std::string prefix = prefixOf(name);
        for (const Asset* asset : assets) {
            const std::string file = asset->path.substr(prefix.size());
            addon.files.push_back(file);
            if (file == kManifest) {
                if (std::optional<std::string> text = readAsset(*asset)) {
                    text::Message ignored;
                    KitAddon read = readManifest(*text, ignored);
                    read.files = std::move(addon.files);
                    addon = std::move(read);
                }
            }
        }
        addon.name = name;  // the folder's: what the variants name
        std::sort(addon.files.begin(), addon.files.end());
        addons.push_back(std::move(addon));
    }
    return addons;
}

std::optional<KitAddon> projectKitAddon(const Game& game, const std::string& name)
{
    for (KitAddon& addon : projectKitAddons(game)) {
        if (addon.name == name) {
            return std::move(addon);
        }
    }
    return std::nullopt;
}

std::vector<std::string> variantKitAddons(const Component& variant)
{
    std::vector<std::string> names;
    const Value* gameYaml = variant.fields.find(runtime::kGameGameYaml);
    const Value* list = gameYaml ? gameYaml->find("kitAddons") : nullptr;
    if (list && list->isList()) {
        for (const Value& item : list->items()) {
            if (item.isScalar() && isKitAddonName(item.text()) &&
                std::find(names.begin(), names.end(), item.text()) == names.end()) {
                names.push_back(item.text());
            }
        }
    }
    return names;
}

void setVariantKitAddon(Component& variant, const std::string& name, bool used)
{
    std::vector<std::string> names = variantKitAddons(variant);
    const auto at = std::find(names.begin(), names.end(), name);
    if (used == (at != names.end())) {
        return;
    }
    if (used) {
        names.push_back(name);
    } else {
        names.erase(at);
    }
    Value* gameYaml = variant.fields.find(runtime::kGameGameYaml);
    if (!gameYaml || !gameYaml->isMap()) {
        variant.fields.set(runtime::kGameGameYaml, Value::map());
        gameYaml = variant.fields.find(runtime::kGameGameYaml);
    }
    if (names.empty()) {
        gameYaml->remove("kitAddons");
        return;
    }
    Value list = Value::list();
    for (const std::string& each : names) {
        list.push(Value::string(each));
    }
    gameYaml->set("kitAddons", std::move(list));
}

int64_t kitVersion(const std::filesystem::path& kitFolder)
{
    std::error_code code;
    if (kitFolder.empty() || !std::filesystem::is_regular_file(kitFolder / "kit.yaml", code)) {
        return 0;
    }
    const io::YamlParseResult parsed = io::readYamlFile(kitFolder / "kit.yaml");
    const Value* version = parsed.error.empty() ? parsed.document.find("version") : nullptr;
    return version && version->isScalar() ? version->toInteger().value_or(0) : 0;
}

KitAddonResult addKitAddon(Game& game, const std::filesystem::path& source, Component* variant,
                           int64_t kitLevel)
{
    KitAddonResult result;
    std::map<std::string, std::string> files = readSource(source, result.error);
    if (!result.error.empty()) {
        return result;
    }
    const auto manifest = files.find(kManifest);
    if (manifest == files.end()) {
        result.error = text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is no kit add-on: it has no addon.yaml"),
            text::literal(io::utf8FromPath(source)));
        return result;
    }
    KitAddon addon = readManifest(manifest->second, result.error);
    if (!result.error.empty()) {
        return result;
    }
    const bool hasLua = std::any_of(files.begin(), files.end(), [](const auto& file) {
        return file.first.find('/') == std::string::npos && file.first.size() > 4 &&
               file.first.compare(file.first.size() - 4, 4, ".lua") == 0;
    });
    if (!hasLua) {
        result.error = text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "the kit add-on %1 has no .lua file"),
            text::literal(addon.name));
        return result;
    }
    if (kitLevel > 0 && addon.requiresKit > kitLevel) {
        result.error = text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core",
                              "the kit add-on %1 %2 needs the kit's level %3; the kit beside "
                              "ppuc-pinmame is level %4 (a newer ppuc is needed)"),
            text::literal(addon.name), text::literal(addon.version),
            text::literal(std::to_string(addon.requiresKit)),
            text::literal(std::to_string(kitLevel)));
        return result;
    }
    if (std::optional<KitAddon> old = projectKitAddon(game, addon.name)) {
        result.replaced = old->version.empty() ? std::string("?") : old->version;
    }
    const std::string prefix = prefixOf(addon.name);
    auto& assets = game.assets();
    assets.erase(std::remove_if(assets.begin(), assets.end(),
                                [&](const Asset& asset) { return startsWith(asset.path, prefix); }),
                 assets.end());
    for (auto& [path, bytes] : files) {
        Asset asset;
        asset.path = prefix + path;
        asset.bytes = std::make_shared<const std::string>(std::move(bytes));
        assets.push_back(std::move(asset));
        addon.files.push_back(path);
    }
    std::sort(addon.files.begin(), addon.files.end());
    if (variant) {
        setVariantKitAddon(*variant, addon.name, true);
    }
    result.addon = std::move(addon);
    result.ok = true;
    return result;
}

bool removeKitAddon(Game& game, const std::string& name, text::Message& error)
{
    for (const Component* variant : runtime::variants(game)) {
        const std::vector<std::string> used = variantKitAddons(*variant);
        if (std::find(used.begin(), used.end(), name) != used.end()) {
            error = text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "the variant %1 still uses the kit add-on %2"),
                                  text::literal(model::textField(variant->fields, "title")),
                                  text::literal(name));
            return false;
        }
    }
    const std::string prefix = prefixOf(name);
    auto& assets = game.assets();
    const std::size_t before = assets.size();
    assets.erase(std::remove_if(assets.begin(), assets.end(),
                                [&](const Asset& asset) { return startsWith(asset.path, prefix); }),
                 assets.end());
    return assets.size() != before;
}

} // namespace ppucconfig::project
