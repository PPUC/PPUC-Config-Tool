#include "project/AssetFields.h"

#include <algorithm>
#include <cctype>

#include "io/Utf8Path.h"
#include "project/TableFolder.h"
#include "runtime/Variants.h"

namespace ppucconfig::project {

using model::Asset;
using model::Component;
using model::Game;
using value::Value;

namespace {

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

// The game folder path of an asset of the component (a variant's below its prefix, the
// machine's as it is), or nothing for another's or project media.
std::optional<std::string> gamePathOf(const Asset& asset, const Component& component)
{
    if (component.kind == model::ComponentKind::Variant) {
        const std::string prefix = runtime::variantFilesPrefix(component.id);
        if (startsWith(asset.path, prefix)) {
            return asset.path.substr(prefix.size());
        }
        return std::nullopt;
    }
    if (model::isProjectMedia(asset.path)) {
        return std::nullopt;
    }
    return asset.path;
}

std::vector<std::string> filesOf(const Game& game, const Component& component, AssetKind kind)
{
    std::vector<std::string> files;
    for (const Asset& asset : game.assets()) {
        if (const std::optional<std::string> path = gamePathOf(asset, component);
            path && isAssetOfKind(*path, kind)) {
            files.push_back(*path);
        }
    }
    return files;
}

void removeFiles(Game& game, const Component& component, AssetKind kind)
{
    auto& assets = game.assets();
    assets.erase(std::remove_if(assets.begin(), assets.end(),
                                [&](const Asset& asset) {
                                    const std::optional<std::string> path = gamePathOf(asset, component);
                                    return path && isAssetOfKind(*path, kind);
                                }),
                 assets.end());
}

// The files of a folder, by their path below it; hidden ones (.DS_Store) left out.
std::vector<std::pair<std::string, std::filesystem::path>> folderFiles(const std::filesystem::path& folder)
{
    std::vector<std::pair<std::string, std::filesystem::path>> files;
    std::error_code code;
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
            files.emplace_back(io::utf8FromPath(it->path().lexically_relative(folder).generic_string()),
                               it->path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

bool exists(const std::filesystem::path& path, bool folder)
{
    std::error_code code;
    return folder ? std::filesystem::is_directory(path, code) : std::filesystem::is_regular_file(path, code);
}

} // namespace

const std::array<AssetKindInfo, 5>& assetKinds()
{
    static const std::array<AssetKindInfo, 5> kinds = {{
        {AssetKind::VpxTable, "vpxTable", false, ".vpx"},
        {AssetKind::Backglass, "directb2s", false, ".directb2s"},
        {AssetKind::PupPack, "pupPack", true, ""},
        {AssetKind::AltSoundPack, "altsoundPack", true, ""},
        {AssetKind::Rom, "romFile", false, ".zip"},
    }};
    return kinds;
}

const AssetKindInfo& assetKindInfo(AssetKind kind)
{
    for (const AssetKindInfo& info : assetKinds()) {
        if (info.kind == kind) {
            return info;
        }
    }
    return assetKinds().front();
}

bool isAssetOfKind(const std::string& gamePath, AssetKind kind)
{
    switch (kind) {
    case AssetKind::VpxTable:
        return gamePath.find('/') == std::string::npos && endsWithNoCase(gamePath, ".vpx");
    case AssetKind::Backglass:
        return gamePath.find('/') == std::string::npos && endsWithNoCase(gamePath, ".directb2s");
    case AssetKind::PupPack:
        return startsWith(gamePath, "pup/pupvideos/");
    case AssetKind::AltSoundPack:
        return startsWith(gamePath, "pinmame/altsound/");
    case AssetKind::Rom:
        return startsWith(gamePath, "pinmame/roms/");
    }
    return false;
}

std::optional<std::filesystem::path> assetFieldPath(const Component& component, AssetKind kind,
                                                    const std::optional<std::filesystem::path>& project,
                                                    bool* deactivated)
{
    if (deactivated) {
        *deactivated = false;
    }
    const Value* value = component.fields.find(assetKindInfo(kind).key);
    if (!value || !value->isScalar()) {
        return std::nullopt;
    }
    if (!value->isString() && value->toBool() == false) {
        if (deactivated) {
            *deactivated = true;
        }
        return std::nullopt;
    }
    return tableFile(value->text(), project);
}

ResolvedAsset resolveAsset(const Game& game, const std::string& componentId, AssetKind kind,
                           const std::optional<std::filesystem::path>& project)
{
    ResolvedAsset resolved;
    const Component* component = game.find(componentId);
    if (!component) {
        return resolved;
    }
    const bool folder = assetKindInfo(kind).folder;
    auto fromField = [&](const Component& owner, AssetSource source) {
        bool off = false;
        const std::optional<std::filesystem::path> path = assetFieldPath(owner, kind, project, &off);
        if (off && owner.kind == model::ComponentKind::Variant) {
            resolved.source = AssetSource::Deactivated;
            return true;
        }
        if (path) {
            resolved.source = source;
            resolved.path = path;
            resolved.found = exists(*path, folder);
            return true;
        }
        return false;
    };
    auto fromFiles = [&](const Component& owner, AssetSource source) {
        std::vector<std::string> files = filesOf(game, owner, kind);
        if (files.empty()) {
            return false;
        }
        resolved.source = source;
        resolved.files = std::move(files);
        resolved.found = true;
        return true;
    };
    if (component->kind == model::ComponentKind::Variant) {
        if (fromField(*component, AssetSource::VariantField) ||
            fromFiles(*component, AssetSource::VariantFiles)) {
            return resolved;
        }
        // A custom game plays its own rules: no ROM unless it names one.
        if (kind == AssetKind::Rom && runtime::variantEngine(*component) == "script") {
            resolved.source = AssetSource::Deactivated;
            return resolved;
        }
    }
    if (fromField(game.game(), AssetSource::MachineField) ||
        fromFiles(game.game(), AssetSource::MachineFiles)) {
        return resolved;
    }
    return resolved;
}

std::string assetRomName(const Game& game, const Component& variant)
{
    std::string rom = runtime::variantRom(variant);
    if (!rom.empty()) {
        return rom;
    }
    for (const Component* other : runtime::variants(game)) {
        if (runtime::variantEngine(*other) == "pinmame" && !runtime::variantRom(*other).empty()) {
            return runtime::variantRom(*other);
        }
    }
    return {};
}

Game withAssetFields(const Game& game, const std::string& variantId,
                     const std::optional<std::filesystem::path>& project)
{
    Game result = game;
    const Component* variant = game.find(variantId);
    if (!variant || variant->kind != model::ComponentKind::Variant) {
        return result;
    }
    const std::string prefix = runtime::variantFilesPrefix(variantId);
    const std::string rom = assetRomName(game, *variant);
    auto add = [&](const std::string& gamePath, const std::filesystem::path& file) {
        Asset asset;
        asset.path = prefix + gamePath;
        asset.sourceFile = file;
        result.assets().push_back(std::move(asset));
    };
    // The table first: the backglass is named after it.
    for (const AssetKind kind : {AssetKind::VpxTable, AssetKind::Backglass, AssetKind::PupPack,
                                 AssetKind::AltSoundPack, AssetKind::Rom}) {
        const ResolvedAsset resolved = resolveAsset(game, variantId, kind, project);
        switch (resolved.source) {
        case AssetSource::Deactivated:
        case AssetSource::VariantField:
        case AssetSource::MachineField:
            removeFiles(result, *variant, kind);
            removeFiles(result, result.game(), kind);
            break;
        case AssetSource::VariantFiles:
            removeFiles(result, result.game(), kind);
            break;
        case AssetSource::MachineFiles:
        case AssetSource::None:
            break;
        }
        if ((resolved.source != AssetSource::VariantField && resolved.source != AssetSource::MachineField) ||
            !resolved.found || !resolved.path) {
            continue;
        }
        const std::filesystem::path& path = *resolved.path;
        switch (kind) {
        case AssetKind::VpxTable:
            add(io::utf8FromPath(path.filename()), path);
            break;
        case AssetKind::Backglass: {
            // Beside the table under its name, as VPX finds it.
            std::string name = io::utf8FromPath(path.stem());
            for (const Asset& asset : result.assets()) {
                const std::optional<std::string> gamePath = gamePathOf(asset, *variant);
                if (gamePath && isAssetOfKind(*gamePath, AssetKind::VpxTable)) {
                    name = gamePath->substr(0, gamePath->size() - 4);
                    break;
                }
            }
            add(name + ".directb2s", path);
            break;
        }
        case AssetKind::Rom:
            add("pinmame/roms/" + (rom.empty() ? io::utf8FromPath(path.stem()) : rom) + ".zip", path);
            break;
        case AssetKind::AltSoundPack:
        case AssetKind::PupPack: {
            const std::string base = (kind == AssetKind::PupPack ? "pup/pupvideos/" : "pinmame/altsound/") +
                                     (rom.empty() ? io::utf8FromPath(path.filename()) : rom) + "/";
            for (const auto& [relative, file] : folderFiles(path)) {
                add(base + relative, file);
            }
            break;
        }
        }
    }
    return result;
}

std::optional<text::Message> romProblem(const Game& game, const std::string& variantId,
                                        const std::optional<std::filesystem::path>& project)
{
    const Component* variant = game.find(variantId);
    if (!variant || variant->kind != model::ComponentKind::Variant) {
        return std::nullopt;
    }
    const std::string rom = runtime::variantRom(*variant);
    const ResolvedAsset resolved = resolveAsset(game, variantId, AssetKind::Rom, project);
    if (resolved.source == AssetSource::Deactivated) {
        return std::nullopt;
    }
    if (resolved.source == AssetSource::None) {
        if (runtime::variantEngine(*variant) == "pinmame") {
            return text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                   "no ROM file for %1: choose one, here or on the machine"),
                                 rom.empty() ? std::string("?") : rom);
        }
        return std::nullopt;
    }
    if (rom.empty()) {
        return std::nullopt;
    }
    if (resolved.path) {
        if (!resolved.found) {
            return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not found"),
                                 io::utf8FromPath(*resolved.path));
        }
        const std::string name = io::utf8FromPath(resolved.path->stem());
        if (name != rom) {
            return text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                   "the ROM file is %1.zip, the ROM %2: PinMAME looks "
                                                   "for %2.zip, and the file is written as that"),
                                 name, rom);
        }
        return std::nullopt;
    }
    const std::string wanted = "pinmame/roms/" + rom + ".zip";
    if (std::find(resolved.files.begin(), resolved.files.end(), wanted) == resolved.files.end()) {
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                               "no %1 among the ROM files: PinMAME looks for it by the ROM's name"),
                             rom + ".zip");
    }
    return std::nullopt;
}

} // namespace ppucconfig::project
