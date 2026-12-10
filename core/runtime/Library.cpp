#include "runtime/Library.h"

#include <algorithm>
#include <cctype>
#include <map>

#include "model/Schema.h"
#include "model/Sources.h"
#include "runtime/Handbooks.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

namespace ppucconfig::runtime {

using model::Component;
using model::ComponentKind;

namespace {

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.rfind(prefix, 0) == 0;
}

bool endsWithAny(const std::string& path, std::initializer_list<const char*> extensions)
{
    const std::string name = lower(path);
    return std::any_of(extensions.begin(), extensions.end(), [&](const char* extension) {
        const std::string end(extension);
        return name.size() > end.size() &&
               name.compare(name.size() - end.size(), end.size(), end) == 0;
    });
}

std::string fileName(const std::string& path)
{
    const std::size_t slash = path.rfind('/', path.size() > 1 ? path.size() - 2 : 0);
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    if (!name.empty() && name.back() == '/') {
        name.pop_back();
    }
    return name;
}

// The folder a pack or the scoreboard is, for a file of it; empty for a file of its own.
std::string groupFolder(const std::string& place)
{
    for (const char* prefix :
         {"pinmame/altsound/", "pinmame/altcolor/", "pup/pupvideos/"}) {
        if (startsWith(place, prefix)) {
            const std::size_t slash = place.find('/', std::string(prefix).size());
            return slash == std::string::npos ? std::string() : place.substr(0, slash + 1);
        }
    }
    if (startsWith(place, "scoreboard/")) {
        return "scoreboard/";
    }
    return {};
}

bool isTranslite(const std::string& place, bool attract)
{
    if (place.find('/') != std::string::npos) {
        return false;
    }
    const std::string name = lower(place);
    const std::size_t dot = name.rfind('.');
    const std::string base = dot == std::string::npos ? name : name.substr(0, dot);
    return attract ? (base == "translite-off" || base == "translite-attract")
                   : (base == "translite-on" || base == "translite");
}

} // namespace

AssetType assetTypeOf(const std::string& path)
{
    if (startsWith(path, "pinmame/roms/")) {
        return AssetType::Rom;
    }
    if (startsWith(path, "pinmame/altsound/")) {
        return AssetType::AltSound;
    }
    if (startsWith(path, "pinmame/altcolor/")) {
        return AssetType::Colorization;
    }
    if (startsWith(path, "pup/pupvideos/")) {
        return AssetType::PupPack;
    }
    if (startsWith(path, "scoreboard/")) {
        return AssetType::Scoreboard;
    }
    if (endsWithAny(path, {".directb2s"})) {
        return AssetType::Backglass;
    }
    if (endsWithAny(path, {".vpx"})) {
        return AssetType::Table;
    }
    if (endsWithAny(path, {".png", ".jpg", ".jpeg", ".gif", ".bmp", ".webp"})) {
        return AssetType::Image;
    }
    if (endsWithAny(path, {".mp4", ".m4v", ".mov", ".webm", ".mkv", ".avi", ".f4v", ".mpg"})) {
        return AssetType::Video;
    }
    if (endsWithAny(path, {".ogg", ".mp3", ".wav", ".flac", ".m4a", ".aac"})) {
        return AssetType::Audio;
    }
    if (endsWithAny(path, {".pdf", ".txt", ".md", ".doc", ".docx", ".odt"})) {
        return AssetType::Document;
    }
    return AssetType::Other;
}

std::vector<LibraryEntry> library(const model::Game& game)
{
    std::map<std::string, LibraryEntry> entries;
    std::vector<std::string> order;
    for (const model::Asset& asset : game.assets()) {
        std::string owner;
        std::string place = asset.path;
        if (startsWith(asset.path, kVariantFilesFolder)) {
            const std::string rest = asset.path.substr(std::string(kVariantFilesFolder).size());
            const std::size_t slash = rest.find('/');
            if (slash == std::string::npos) {
                continue;
            }
            owner = rest.substr(0, slash);
            place = rest.substr(slash + 1);
        }
        const std::string group = model::isProjectMedia(place) ? std::string() : groupFolder(place);
        const std::string where = group.empty() ? place : group;
        const std::string id = owner + "|" + where;
        auto [it, added] = entries.try_emplace(id);
        LibraryEntry& entry = it->second;
        if (added) {
            order.push_back(id);
            entry.id = id;
            entry.owner = owner;
            entry.place = where;
            entry.name = fileName(where);
            entry.type = assetTypeOf(where);
            if (!group.empty()) {
                entry.role = entry.type == AssetType::Scoreboard ? AssetRole::Scoreboard
                                                                 : AssetRole::Pack;
            } else if (model::isProjectMedia(place)) {
                entry.role = startsWith(place, std::string(model::kProjectMediaFolder) + "manuals/")
                                 ? AssetRole::Document
                             : entry.type == AssetType::Image ? AssetRole::ProjectPicture
                                                              : AssetRole::File;
            } else if (entry.type == AssetType::Rom) {
                entry.role = AssetRole::Rom;
            } else if (isTranslite(place, false)) {
                entry.role = AssetRole::Translite;
            } else if (isTranslite(place, true)) {
                entry.role = AssetRole::TransliteAttract;
            } else if (entry.type == AssetType::Backglass) {
                entry.role = AssetRole::Backglass;
            } else if (entry.type == AssetType::Table) {
                entry.role = AssetRole::Table;
            } else if (startsWith(place, std::string(kMusicFolder) + "/")) {
                entry.role = AssetRole::Music;
            } else if (startsWith(place, std::string(kSlidesFolder) + "/")) {
                entry.role = AssetRole::SlideImage;
            }
        }
        entry.paths.push_back(asset.path);
        if (entry.paths.size() == 1 &&
            ((!owner.empty() && where == kPlayerHandbookFile) ||
             (owner.empty() && startsWith(place, std::string(model::kManualsFolder)) &&
              entry.type == AssetType::Document && place.size() > 3 &&
              place.compare(place.size() - 3, 3, ".md") == 0))) {
            entry.role = AssetRole::Handbook;
        }
    }

    // Who uses a slide's picture, a start menu card's image and a source's document.
    const std::vector<model::Source> sources = model::sources(game);
    std::vector<LibraryEntry> result;
    for (const std::string& id : order) {
        LibraryEntry entry = entries[id];
        if (entry.role == AssetRole::SlideImage) {
            const std::string name = entry.place.substr(std::string(kSlidesFolder).size() + 1);
            for (const Component* slide : game.ofKind(ComponentKind::Slide)) {
                if (model::textField(slide->fields, "image") == name) {
                    entry.usedBy.push_back(model::textField(slide->fields, "title"));
                }
            }
        }
        if (entry.role == AssetRole::Document) {
            for (const model::Source& source : sources) {
                if (source.file == entry.place) {
                    if (source.kind == model::SourceKind::Manual) {
                        entry.role = AssetRole::Manual;
                    }
                    entry.usedBy.push_back(source.title.empty() ? source.tag : source.title);
                }
            }
        }
        for (const Component* variant : variants(game)) {
            if (!entry.owner.empty() && entry.owner != variant->id) {
                continue;
            }
            for (const char* key : {"ini.Menu.Image", "ini.Menu.SelectedImage"}) {
                const value::Value* image = model::fieldAt(variant->fields, key);
                if (image && image->isScalar() && image->text() == entry.place) {
                    entry.role = AssetRole::MenuImage;
                    entry.usedBy.push_back(model::textField(variant->fields, "title"));
                }
            }
        }
        result.push_back(std::move(entry));
    }
    return result;
}

std::vector<model::Asset> placedAt(const model::Game& game, const LibraryEntry& entry,
                                   const std::string& place)
{
    const std::string stored =
        entry.owner.empty() ? entry.place : variantFilesPrefix(entry.owner) + entry.place;
    std::vector<model::Asset> placed;
    for (const model::Asset& asset : game.assets()) {
        if (std::find(entry.paths.begin(), entry.paths.end(), asset.path) == entry.paths.end()) {
            continue;
        }
        model::Asset copy = asset;
        if (!entry.place.empty() && entry.place.back() == '/' && !place.empty() &&
            place.back() == '/') {
            copy.path = place + asset.path.substr(stored.size());
        } else {
            copy.path = place;
        }
        placed.push_back(std::move(copy));
    }
    return placed;
}

} // namespace ppucconfig::runtime
