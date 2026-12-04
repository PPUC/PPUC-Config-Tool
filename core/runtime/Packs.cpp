#include "runtime/Packs.h"
#include "runtime/Variants.h"

#include <algorithm>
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
constexpr const char* kAltColorFolder = "pinmame/altcolor/";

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

// Sets the error of a plan or a result, in English and as a message.
template <typename Result> void refuse(Result& result, text::Message message)
{
    result.error = text::render(message);
    result.errorText = std::move(message);
}

} // namespace

PackPlan planPack(PackKind kind, const std::string& rom, const std::vector<std::string>& entries)
{
    PackPlan plan;
    if (rom.empty() || !io::zipEntryIsSafe(rom) || rom.find('/') != std::string::npos) {
        refuse(plan,
               text::message(
                   QT_TRANSLATE_NOOP("ppucconfig::core",
                                     "the game has no ROM name ([Game] Rom in ppuc.ini) to put "
                                     "the pack under")));
        return plan;
    }
    std::vector<std::string> names;
    for (const std::string& name : entries) {
        if (!io::zipEntryIsSafe(name)) {
            refuse(
                plan,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "the archive has an entry that leaves its folder "
                                                "(%1); it is left out whole"),
                              name));
            return plan;
        }
        if (!isMacMetadata(name) && !name.empty() && name.back() != '/') {
            names.push_back(name);
        }
    }
    if (names.empty()) {
        refuse(plan,
               text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "the archive has no files")));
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
    plan.folder = kind == PackKind::AltSound   ? std::string(kAltSoundFolder) + rom + "/"
                  : kind == PackKind::AltColor ? std::string(kAltColorFolder) + rom + "/"
                                               : std::string(kPupFolder) +
                                                     (wrapper.empty() ? rom : wrapper) + "/";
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
        refuse(result,
               text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not a zip archive"),
                             io::utf8FromPath(zip.filename())));
        return result;
    }
    const PackPlan plan = planPack(kind, rom, reader.entryNames());
    if (!plan.error.empty()) {
        refuse(result, plan.errorText);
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

PackResult packFromFolder(PackKind kind, const std::string& rom,
                          const std::filesystem::path& folder)
{
    PackResult result;
    std::error_code code;
    if (!std::filesystem::is_directory(folder, code)) {
        refuse(result, text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not a folder"),
                                     io::utf8FromPath(folder)));
        return result;
    }
    // The folder's files as the entries of a zip that holds the folder: named as the folder is.
    const std::string top = io::utf8FromPath(folder.filename());
    std::vector<std::string> entries;
    std::map<std::string, std::filesystem::path> files;
    auto it = std::filesystem::recursive_directory_iterator(
        folder, std::filesystem::directory_options::skip_permission_denied, code);
    for (; !code && it != std::filesystem::recursive_directory_iterator(); it.increment(code)) {
        if (it->is_regular_file(code)) {
            const std::string entry =
                top + "/" + io::utf8FromPath(it->path().lexically_relative(folder));
            entries.push_back(entry);
            files[entry] = it->path();
        }
    }
    std::sort(entries.begin(), entries.end());
    const PackPlan plan = planPack(kind, rom, entries);
    if (!plan.error.empty()) {
        refuse(result, plan.errorText);
        return result;
    }
    result.folder = plan.folder;
    for (const auto& [entry, path] : plan.files) {
        model::Asset asset;
        asset.path = path;
        asset.sourceFile = files[entry];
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
        refuse(result,
               text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "the pack cannot be unpacked")));
        return result;
    }
    {
        io::ZipReader reader(file);
        PackPlan plan;
        if (reader.isOpen()) {
            plan = planPack(kind, rom, reader.entryNames());
        } else {
            refuse(plan,
                   text::message(
                       QT_TRANSLATE_NOOP("ppucconfig::core", "the pack is not a zip archive")));
        }
        if (!plan.error.empty()) {
            refuse(result, plan.errorText);
        } else {
            result.folder = plan.folder;
            for (const auto& [entry, path] : plan.files) {
                std::optional<std::string> bytes = reader.read(entry);
                if (!bytes) {
                    refuse(result,
                           text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                           "the pack's %1 cannot be read"),
                                         entry));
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
    return startsWith(path, kAltSoundFolder) || startsWith(path, kPupFolder) ||
           startsWith(path, kAltColorFolder);
}

std::vector<PackFolder> packFolders(const model::Game& game)
{
    std::map<std::string, PackFolder> folders;
    for (const model::Asset& asset : game.assets()) {
        for (const auto& [prefix, kind] :
             {std::pair{std::string(kAltSoundFolder), PackKind::AltSound},
              std::pair{std::string(kPupFolder), PackKind::Pup},
              std::pair{std::string(kAltColorFolder), PackKind::AltColor}}) {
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
    if (rom && rom->isScalar() && !rom->text().empty()) {
        return rom->text();
    }
    // A project with variants: the default variant's ROM.
    const model::Component* variant = defaultVariant(game);
    return variant ? variantRom(*variant) : std::string();
}

} // namespace ppucconfig::runtime
