#include "runtime/AltSoundPack.h"

#include <algorithm>
#include <cstdio>
#include <set>
#include <utility>

namespace ppucconfig::runtime {

namespace {

std::string trim(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

// Whether libaltsound's std::stof() / std::stoul() read the field without throwing.
bool isDecimal(const std::string& text, bool allowFraction)
{
    const std::string value = trim(text);
    if (value.empty()) {
        return false;
    }
    try {
        std::size_t used = 0;
        if (allowFraction) {
            (void)std::stof(value, &used);
        } else {
            (void)std::stoul(value, &used);
        }
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<std::string> classicHeader()
{
    std::vector<std::string> header;
    for (std::size_t i = 0; i < kAltSoundClassicColumns; ++i) {
        header.emplace_back(altSoundColumns()[i]);
    }
    return header;
}

PackIssue issue(bool error, std::size_t line, text::Message text)
{
    PackIssue result;
    result.error = error;
    result.line = line;
    result.file = kAltSoundCsvFile;
    result.text = std::move(text);
    return result;
}

} // namespace

const std::vector<std::string_view>& altSoundColumns()
{
    static const std::vector<std::string_view> columns = {
        "ID",    "CHANNEL",    "DUCK",     "GAIN",  "LOOP",        "STOP",
        "NAME",  "FNAME",      "GROUP",    "STOPS", "LOOP_START",  "LOOP_END",
        "DUCKS", "DUCK_ATTACK", "DUCK_HOLD", "DUCK_RELEASE"};
    return columns;
}

AltSoundPack readAltSoundPack(const std::vector<model::Asset>& assets, const std::string& folder)
{
    AltSoundPack pack;
    pack.folder = folder;
    pack.files = packFilesIn(assets, folder);
    pack.csv = readPackCsv(assets, folder, kAltSoundCsvFile, classicHeader());
    if (!pack.csv.original) {
        const bool gsound = std::any_of(pack.files.begin(), pack.files.end(),
                                        [](const std::string& file) {
                                            return sameNameIgnoringCase(file, "g-sound.csv");
                                        });
        pack.unsupported =
            gsound ? text::message(QT_TRANSLATE_NOOP(
                         "ppucconfig::core",
                         "This is a G-Sound pack (g-sound.csv); the editor opens AltSound packs "
                         "with an altsound.csv only."))
                   : text::message(QT_TRANSLATE_NOOP(
                         "ppucconfig::core",
                         "The pack has no altsound.csv (a legacy pack); the editor opens AltSound "
                         "packs with an altsound.csv only."));
    }
    return pack;
}

AltSoundPack newAltSoundPack(const std::string& folder)
{
    AltSoundPack pack;
    pack.folder = folder;
    pack.csv = readPackCsv({}, folder, kAltSoundCsvFile, classicHeader());
    return pack;
}

std::vector<model::Asset> changedAltSoundFiles(const AltSoundPack& pack)
{
    std::vector<model::Asset> changed;
    if (pack.unsupported.empty()) {
        if (std::optional<model::Asset> asset = changedPackCsv(pack.csv)) {
            changed.push_back(std::move(*asset));
        }
    }
    return changed;
}

int altSoundColumn(const AltSoundPack& pack, std::string_view name)
{
    // The classic columns by their place, whatever the header calls them.
    for (std::size_t i = 0; i < kAltSoundClassicColumns; ++i) {
        if (altSoundColumns()[i] == name) {
            return static_cast<int>(i);
        }
    }
    const int found = pack.csv.csv.column(name);
    return found >= static_cast<int>(kAltSoundClassicColumns) ? found : -1;
}

int altSoundColumn(AltSoundPack& pack, std::string_view name, bool add)
{
    const int found = altSoundColumn(std::as_const(pack), name);
    if (found >= 0 || !add) {
        return found;
    }
    io::CsvLine& header = pack.csv.csv.header;
    // The optional columns come after FNAME.
    if (header.fields.size() < kAltSoundClassicColumns) {
        header.fields.resize(kAltSoundClassicColumns);
    }
    header.fields.emplace_back(name);
    return static_cast<int>(header.fields.size() - 1);
}

std::string altSoundId(unsigned long id)
{
    char text[16];
    std::snprintf(text, sizeof text, "0x%04lX", id);
    return text;
}

std::optional<unsigned long> parseAltSoundId(std::string_view text)
{
    std::string value = trim(std::string(text));
    if (value.size() > 2 && value[0] == '0' && (value[1] == 'x' || value[1] == 'X')) {
        value = value.substr(2);
    }
    if (value.empty() || value.size() > 8 ||
        value.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
        return std::nullopt;
    }
    return std::stoul(value, nullptr, 16);
}

unsigned long nextAltSoundId(const AltSoundPack& pack)
{
    unsigned long next = 0x1000;
    for (const std::size_t index : pack.csv.csv.rows()) {
        if (const std::optional<unsigned long> id =
                parseAltSoundId(pack.csv.csv.lines[index].field(0));
            id && *id >= next) {
            next = *id + 1;
        }
    }
    return next;
}

std::size_t addAltSoundRow(AltSoundPack& pack, unsigned long id, const std::string& name,
                           const std::string& file)
{
    io::CsvLine line;
    line.fields = {altSoundId(id), "-1", "100", "100", "0", "0", altSoundFieldText(name),
                   altSoundFieldText(file)};
    pack.csv.csv.lines.push_back(std::move(line));
    return pack.csv.csv.lines.size() - 1;
}

std::string altSoundFieldText(std::string_view text)
{
    std::string result;
    for (const char c : text) {
        if (c == ',') {
            result += ' ';
        } else if (c != '"' && c != '\n' && c != '\r') {
            result += c;
        }
    }
    return result;
}

std::vector<PackIssue> checkAltSoundPack(const AltSoundPack& pack)
{
    std::vector<PackIssue> issues;
    if (!pack.unsupported.empty()) {
        return issues;
    }
    std::set<std::string> files(pack.files.begin(), pack.files.end());
    const int fname = altSoundColumn(pack, "FNAME");
    for (const std::size_t index : pack.csv.csv.rows()) {
        const io::CsvLine& line = pack.csv.csv.lines[index];
        const std::string id = trim(line.field(0));
        if (!parseAltSoundId(id)) {
            issues.push_back(issue(
                true, index,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The ID %1 is no hex number: AltSound does not "
                                                "load the pack."),
                              id)));
            continue;
        }
        for (std::size_t column = 0; column < line.fields.size(); ++column) {
            // A comma in a field split it when the line was read: there are more fields.
            if (line.quoted.size() > column && line.quoted[column] &&
                line.fields[column].find(',') != std::string::npos) {
                issues.push_back(issue(
                    true, index,
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "The sound %1 has a comma in a field: "
                                                    "AltSound splits the line there."),
                                  id)));
                break;
            }
        }
        if (line.fields.size() < 6) {
            issues.push_back(issue(
                true, index,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The sound %1 has fewer than 6 columns: AltSound "
                                                "does not load the pack."),
                              id)));
            continue;
        }
        const std::string channel = trim(line.field(1));
        if (!channel.empty() && channel != "-1" && channel != "0" && channel != "1") {
            issues.push_back(issue(
                false, index,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The sound %1 has the channel %2; AltSound knows "
                                                "-1, 0 and 1 and takes -1."),
                              id, channel)));
        }
        if (!isDecimal(line.field(2), true) || !isDecimal(line.field(3), true) ||
            !isDecimal(line.field(4), false) || !isDecimal(line.field(5), false)) {
            issues.push_back(issue(
                true, index,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The sound %1 needs numbers for DUCK, GAIN, LOOP "
                                                "and STOP: AltSound does not load the pack."),
                              id)));
        }
        std::string file = trim(line.field(static_cast<std::size_t>(fname)));
        std::replace(file.begin(), file.end(), '\\', '/');
        if (!file.empty() && file != "-" && !files.count(file)) {
            issues.push_back(issue(
                true, index,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The sound %1 plays %2, which the pack does not "
                                                "have."),
                              id, file)));
        }
    }
    return issues;
}

} // namespace ppucconfig::runtime
