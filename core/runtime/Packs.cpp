#include "runtime/Packs.h"

#include <map>
#include <set>

#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "model/Schema.h"

namespace ppucconfig::runtime {

namespace {

constexpr const char* kAltSoundFolder = "pinmame/altsound/";
constexpr const char* kPupFolder = "pup/pupvideos/";

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.rfind(prefix, 0) == 0;
}

bool isMacMetadata(const std::string& name)
{
    const std::size_t slash = name.rfind('/');
    const std::string last = slash == std::string::npos ? name : name.substr(slash + 1);
    return startsWith(name, "__MACOSX/") || last == ".DS_Store" || startsWith(last, "._");
}

} // namespace

PackPlan planPack(PackKind kind, const std::string& rom, const std::vector<std::string>& entries)
{
    PackPlan plan;
    if (rom.empty() || !io::zipEntryIsSafe(rom) || rom.find('/') != std::string::npos) {
        plan.error = "the game has no ROM name ([Game] Rom in ppuc.ini) to put the pack under";
        return plan;
    }
    std::vector<std::string> names;
    for (const std::string& name : entries) {
        if (!io::zipEntryIsSafe(name)) {
            plan.error = "the archive has an entry that leaves its folder (" + name +
                         "); it is left out whole";
            return plan;
        }
        if (!isMacMetadata(name) && !name.empty() && name.back() != '/') {
            names.push_back(name);
        }
    }
    if (names.empty()) {
        plan.error = "the archive has no files";
        return plan;
    }
    // One folder around everything: the pack's wrapper.
    std::set<std::string> tops;
    bool allInFolders = true;
    for (const std::string& name : names) {
        const std::size_t slash = name.find('/');
        allInFolders = allInFolders && slash != std::string::npos;
        tops.insert(slash == std::string::npos ? name : name.substr(0, slash));
    }
    const std::string wrapper = tops.size() == 1 && allInFolders ? *tops.begin() : std::string();
    plan.folder = kind == PackKind::AltSound
                      ? std::string(kAltSoundFolder) + rom + "/"
                      : std::string(kPupFolder) + (wrapper.empty() ? rom : wrapper) + "/";
    for (const std::string& name : names) {
        const std::string inside = wrapper.empty() ? name : name.substr(wrapper.size() + 1);
        plan.files.emplace_back(name, plan.folder + inside);
    }
    return plan;
}

PackResult packFromZip(PackKind kind, const std::string& rom, const std::filesystem::path& zip)
{
    PackResult result;
    io::ZipReader reader(zip);
    if (!reader.isOpen()) {
        result.error = io::utf8FromPath(zip.filename()) + " is not a zip archive";
        return result;
    }
    const PackPlan plan = planPack(kind, rom, reader.entryNames());
    if (!plan.error.empty()) {
        result.error = plan.error;
        return result;
    }
    result.folder = plan.folder;
    for (const auto& [entry, path] : plan.files) {
        model::Asset asset;
        asset.path = path;
        asset.sourceZip = zip;
        asset.sourceEntry = entry;
        result.assets.push_back(std::move(asset));
    }
    return result;
}

PackResult packFromBytes(PackKind kind, const std::string& rom, const std::string& zipBytes)
{
    PackResult result;
    // miniz reads archives from files here: one in the temporary folder, for as long as it is
    // read.
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / ("ppuc-config-pack-" + model::newUuid() + ".zip");
    if (!io::writeTextFile(file, zipBytes)) {
        result.error = "the pack cannot be unpacked";
        return result;
    }
    {
        io::ZipReader reader(file);
        const PackPlan plan = reader.isOpen() ? planPack(kind, rom, reader.entryNames())
                                              : PackPlan{"the pack is not a zip archive", {}, {}};
        if (!plan.error.empty()) {
            result.error = plan.error;
        } else {
            result.folder = plan.folder;
            for (const auto& [entry, path] : plan.files) {
                std::optional<std::string> bytes = reader.read(entry);
                if (!bytes) {
                    result.error = "the pack's " + entry + " cannot be read";
                    result.assets.clear();
                    break;
                }
                model::Asset asset;
                asset.path = path;
                asset.bytes = std::make_shared<const std::string>(std::move(*bytes));
                result.assets.push_back(std::move(asset));
            }
        }
    }
    std::error_code code;
    std::filesystem::remove(file, code);
    return result;
}

bool isPackFile(const std::string& path)
{
    return startsWith(path, kAltSoundFolder) || startsWith(path, kPupFolder);
}

std::vector<PackFolder> packFolders(const model::Game& game)
{
    std::map<std::string, PackFolder> folders;
    for (const model::Asset& asset : game.assets()) {
        for (const auto& [prefix, kind] :
             {std::pair{std::string(kAltSoundFolder), PackKind::AltSound},
              std::pair{std::string(kPupFolder), PackKind::Pup}}) {
            if (!startsWith(asset.path, prefix)) {
                continue;
            }
            const std::size_t slash = asset.path.find('/', prefix.size());
            if (slash == std::string::npos) {
                continue;
            }
            const std::string folder = asset.path.substr(0, slash + 1);
            PackFolder& entry = folders[folder];
            entry.kind = kind;
            entry.folder = folder;
            ++entry.files;
        }
    }
    std::vector<PackFolder> result;
    for (auto& [folder, entry] : folders) {
        result.push_back(std::move(entry));
    }
    return result;
}

std::string gameRom(const model::Game& game)
{
    const value::Value* rom = model::fieldAt(game.game().fields, "ini.Game.Rom");
    return rom && rom->isScalar() ? rom->text() : std::string();
}

} // namespace ppucconfig::runtime
