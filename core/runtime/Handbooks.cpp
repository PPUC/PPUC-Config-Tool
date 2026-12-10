#include "runtime/Handbooks.h"

#include "model/Sources.h"
#include "runtime/Variants.h"

namespace ppucconfig::runtime {

namespace {

bool hasAsset(const model::Game& game, const std::string& path)
{
    for (const model::Asset& asset : game.assets()) {
        if (asset.path == path) {
            return true;
        }
    }
    return false;
}

bool endsWith(const std::string& text, const std::string& end)
{
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

} // namespace

std::string playerHandbook(const model::Game& game, const std::string& variantId)
{
    const std::string path = variantFilesPrefix(variantId) + kPlayerHandbookFile;
    return hasAsset(game, path) ? path : std::string();
}

std::vector<std::string> authorHandbooks(const model::Game& game)
{
    const std::string folder = model::kManualsFolder;
    std::vector<std::string> out;
    for (const model::Asset& asset : game.assets()) {
        if (asset.path.rfind(folder, 0) == 0 && endsWith(asset.path, ".md")) {
            out.push_back(asset.path);
        }
    }
    return out;
}

} // namespace ppucconfig::runtime
