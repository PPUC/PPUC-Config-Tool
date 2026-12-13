#include "runtime/PackFiles.h"

#include <algorithm>
#include <cctype>
#include <memory>

#include "project/ProjectFile.h"

namespace ppucconfig::runtime {

bool sameNameIgnoringCase(const std::string& a, const std::string& b)
{
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

PackCsv readPackCsv(const std::vector<model::Asset>& assets, const std::string& folder,
                    const std::string& name, const std::vector<std::string>& header)
{
    PackCsv file;
    file.path = folder + name;
    for (const model::Asset& asset : assets) {
        if (asset.path.rfind(folder, 0) != 0 ||
            !sameNameIgnoringCase(asset.path.substr(folder.size()), name)) {
            continue;
        }
        if (std::optional<std::string> bytes = project::readAsset(asset)) {
            file.path = asset.path;
            file.csv = io::parseCsv(*bytes);
            file.original = std::move(*bytes);
            return file;
        }
    }
    file.csv = io::newCsv(header);
    return file;
}

std::optional<model::Asset> changedPackCsv(const PackCsv& file)
{
    std::string bytes = io::writeCsv(file.csv);
    if (file.original && *file.original == bytes) {
        return std::nullopt;
    }
    model::Asset asset;
    asset.path = file.path;
    asset.bytes = std::make_shared<const std::string>(std::move(bytes));
    return asset;
}

std::vector<std::string> packFilesIn(const std::vector<model::Asset>& assets,
                                     const std::string& folder)
{
    std::vector<std::string> files;
    for (const model::Asset& asset : assets) {
        if (asset.path.size() > folder.size() && asset.path.rfind(folder, 0) == 0) {
            files.push_back(asset.path.substr(folder.size()));
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

} // namespace ppucconfig::runtime
