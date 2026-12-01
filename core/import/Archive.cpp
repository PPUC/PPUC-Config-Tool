#include "import/Archive.h"

#include <algorithm>
#include <optional>

#include "import/ContentImport.h"
#include "io/TarGz.h"
#include "io/Utf8Path.h"
#include "model/Game.h"
#include "runtime/RuntimePart.h"

namespace ppucconfig::archive {

namespace {

// config-tool's archives put what matters one or two folders down.
constexpr int kMaxDepth = 4;

std::optional<std::filesystem::path> shallowest(const std::filesystem::path& root,
                                                bool (*matches)(const std::filesystem::path&))
{
    std::vector<std::filesystem::path> level = {root};
    for (int depth = 0; depth <= kMaxDepth && !level.empty(); ++depth) {
        std::vector<std::filesystem::path> next;
        for (const std::filesystem::path& folder : level) {
            if (matches(folder)) {
                return folder;
            }
            std::error_code code;
            for (const auto& entry : std::filesystem::directory_iterator(folder, code)) {
                std::error_code typeCode;
                if (entry.is_directory(typeCode) && !entry.is_symlink(typeCode)) {
                    next.push_back(entry.path());
                }
            }
        }
        // Siblings in a stable order, whatever the file system lists first.
        std::sort(next.begin(), next.end());
        level = std::move(next);
    }
    return std::nullopt;
}

bool isGameFolder(const std::filesystem::path& folder)
{
    std::error_code code;
    return std::filesystem::is_regular_file(folder / runtime::kIoBoardsFile, code);
}

bool isContent(const std::filesystem::path& folder)
{
    return dcd::isContentFolder(folder);
}

} // namespace

Unpacked unpack(const std::filesystem::path& archive, const std::filesystem::path& target)
{
    Unpacked result;
    const io::TarGzResult extracted = io::extractTarGz(archive, target);
    if (!extracted.ok) {
        text::add(result.messages, result.messageTexts, extracted.errorText);
        return result;
    }
    for (const std::string& name : extracted.skipped) {
        text::add(result.messages, result.messageTexts,
                  text::message(
                      QT_TRANSLATE_NOOP("ppucconfig::core", "left out of the archive: %1"), name));
    }
    if (const auto folder = shallowest(target, &isGameFolder)) {
        result.holds = Holds::GameFolder;
        result.folder = *folder;
    } else if (const auto content = shallowest(target, &isContent)) {
        result.holds = Holds::Content;
        result.folder = *content;
    } else {
        text::add(
            result.messages, result.messageTexts,
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                            "%1 holds neither a game folder (io-boards.yaml) nor a "
                                            "content export of config-tool (node/)"),
                          io::utf8FromPath(archive.filename())));
    }
    return result;
}

std::filesystem::path newUnpackFolder()
{
    return std::filesystem::temp_directory_path() / ("ppuc-config-archive-" + model::newUuid());
}

} // namespace ppucconfig::archive
