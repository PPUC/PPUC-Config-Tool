#include "runtime/PupPack.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace ppucconfig::runtime {

namespace {

const std::vector<std::string> kScreensHeader = {"ScreenNum", "ScreenDes", "PlayList", "PlayFile",
                                                 "Loopit",    "Active",    "Priority", "CustomPos"};
const std::vector<std::string> kPlaylistsHeader = {
    "ScreenNum", "Folder", "Des", "AlphaSort", "RestSeconds", "Volume", "Priority"};
const std::vector<std::string> kTriggersHeader = {
    "ID",       "Active",   "Descript", "Trigger", "ScreenNum",   "PlayList", "PlayFile",
    "Volume",   "Priority", "Length",   "Counter", "RestSeconds", "Loop",     "Defaults"};

std::string trim(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

// The number of a field as VPX's string_to_int() reads it; `fallback` for anything else.
long number(const std::string& text, long fallback)
{
    const std::string value = trim(text);
    if (value.empty()) {
        return fallback;
    }
    std::size_t used = 0;
    try {
        const long result = std::stol(value, &used);
        return used == value.size() ? result : fallback;
    } catch (...) {
        return fallback;
    }
}

bool isNumber(const std::string& text)
{
    return number(text, -1) != -1 || trim(text) == "-1";
}

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// The rows of a file with each row's line.
std::vector<std::pair<std::size_t, const io::CsvLine*>> rowsOf(const PackCsv& file)
{
    std::vector<std::pair<std::size_t, const io::CsvLine*>> rows;
    for (const std::size_t index : file.csv.rows()) {
        rows.emplace_back(index, &file.csv.lines[index]);
    }
    return rows;
}

std::size_t append(PackCsv& file, std::vector<std::string> fields)
{
    io::CsvLine line;
    line.fields = std::move(fields);
    file.csv.lines.push_back(std::move(line));
    return file.csv.lines.size() - 1;
}

PackIssue issue(bool error, std::size_t line, const char* file, text::Message text)
{
    PackIssue result;
    result.error = error;
    result.line = line;
    result.file = file;
    result.text = std::move(text);
    return result;
}

} // namespace

PupPack readPupPack(const std::vector<model::Asset>& assets, const std::string& folder)
{
    PupPack pack;
    pack.folder = folder;
    pack.screens = readPackCsv(assets, folder, kPupScreensFile, kScreensHeader);
    pack.playlists = readPackCsv(assets, folder, kPupPlaylistsFile, kPlaylistsHeader);
    pack.triggers = readPackCsv(assets, folder, kPupTriggersFile, kTriggersHeader);
    pack.files = packFilesIn(assets, folder);
    return pack;
}

PupPack newPupPack(const std::string& folder)
{
    PupPack pack = readPupPack({}, folder);
    append(pack.screens, {"2", "Backglass", "", "", "0", "Show", "100", ""});
    return pack;
}

std::vector<model::Asset> changedPupFiles(const PupPack& pack)
{
    std::vector<model::Asset> changed;
    for (const PackCsv* file : {&pack.screens, &pack.playlists, &pack.triggers}) {
        if (std::optional<model::Asset> asset = changedPackCsv(*file)) {
            changed.push_back(std::move(*asset));
        }
    }
    return changed;
}

const std::vector<std::string_view>& pupPlayActions()
{
    static const std::vector<std::string_view> actions = {
        "Normal",       "Loop",     "SplashReset", "SplashReturn", "StopPlayer",
        "StopFile",     "SetBG",    "SkipSamePrty", "QueueSameP",  "QueueAlways",
        "PlaySSF",      "CustomFunc"};
    return actions;
}

const std::vector<std::string_view>& pupScreenModes()
{
    static const std::vector<std::string_view> modes = {
        "Show", "ForceON", "ForcePoP", "ForceBack", "ForcePopBack", "MusicOnly", "Off"};
    return modes;
}

std::vector<std::string> pupPlaylistFolders(const PupPack& pack)
{
    std::vector<std::string> folders;
    for (const auto& [index, line] : rowsOf(pack.playlists)) {
        folders.push_back(line->field(kPlaylistFolder));
    }
    return folders;
}

std::vector<std::string> pupPlaylistFiles(const PupPack& pack, const std::string& playlist)
{
    std::vector<std::string> files;
    if (playlist.empty()) {
        return files;
    }
    const std::string prefix = lower(playlist) + "/";
    for (const std::string& file : pack.files) {
        // Only the folder's own files: VPX does not look into folders below it.
        if (lower(file).rfind(prefix, 0) == 0 &&
            file.find('/', prefix.size()) == std::string::npos) {
            files.push_back(file.substr(prefix.size()));
        }
    }
    return files;
}

std::vector<std::string> pupScreenNumbers(const PupPack& pack)
{
    std::vector<std::string> numbers;
    for (const auto& [index, line] : rowsOf(pack.screens)) {
        numbers.push_back(trim(line->field(kScreenNumber)));
    }
    return numbers;
}

std::size_t addPupTrigger(PupPack& pack, const std::string& playlist, const std::string& file)
{
    long id = 0;
    long d = -1;
    for (const auto& [index, line] : rowsOf(pack.triggers)) {
        id = std::max(id, number(line->field(kTriggerId), 0));
        const std::string trigger = trim(line->field(kTriggerTrigger));
        if (trigger.size() > 1 && (trigger[0] == 'D' || trigger[0] == 'd') &&
            trigger.find(',') == std::string::npos) {
            d = std::max(d, number(trigger.substr(1), -1));
        }
    }
    std::string screen;
    for (const auto& [index, line] : rowsOf(pack.playlists)) {
        if (!playlist.empty() && sameNameIgnoringCase(line->field(kPlaylistFolder), playlist)) {
            screen = trim(line->field(kPlaylistScreen));
        }
    }
    if (screen.empty()) {
        const std::vector<std::string> screens = pupScreenNumbers(pack);
        screen = screens.empty() ? std::string("2") : screens.back();
    }
    return append(pack.triggers, {std::to_string(id + 1), "1", "", "D" + std::to_string(d + 1),
                                  screen, playlist, file, "", "1", "0", "0", "0", "Normal", ""});
}

std::size_t addPupPlaylist(PupPack& pack, const std::string& folder, const std::string& screen)
{
    return append(pack.playlists, {screen, folder, "", "0", "0", "100", "1"});
}

std::size_t addPupScreen(PupPack& pack)
{
    long highest = -1;
    for (const std::string& screen : pupScreenNumbers(pack)) {
        highest = std::max(highest, number(screen, -1));
    }
    return append(pack.screens,
                  {std::to_string(highest + 1), "", "", "", "0", "Show", "100", ""});
}

std::string pupFieldText(std::string_view text)
{
    std::string result;
    for (const char c : text) {
        if (c != '"' && c != '\n' && c != '\r') {
            result += c;
        }
    }
    return result;
}

std::vector<PackIssue> checkPupPack(const PupPack& pack)
{
    std::vector<PackIssue> issues;
    std::set<std::string> folders;
    for (const std::string& file : pack.files) {
        const std::size_t slash = file.find('/');
        if (slash != std::string::npos) {
            folders.insert(lower(file.substr(0, slash)));
        }
    }

    std::set<std::string> playlists;
    for (const auto& [index, line] : rowsOf(pack.playlists)) {
        const std::string folder = line->field(kPlaylistFolder);
        if (line->fields.size() < kPlaylistColumns) {
            issues.push_back(issue(
                true, index, kPupPlaylistsFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The playlist %1 has fewer than 7 columns: PUP "
                                                "leaves it out."),
                              folder)));
            continue;
        }
        if (!folders.count(lower(folder))) {
            issues.push_back(issue(
                true, index, kPupPlaylistsFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The playlist %1 has no folder of that name with "
                                                "files in the pack: PUP leaves it out."),
                              folder)));
            continue;
        }
        if (!playlists.insert(lower(folder)).second) {
            issues.push_back(issue(
                true, index, kPupPlaylistsFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The playlist %1 is there twice: PUP takes the "
                                                "first one only."),
                              folder)));
        }
    }

    std::set<std::string> screens;
    for (const auto& [index, line] : rowsOf(pack.screens)) {
        const std::string screen = trim(line->field(kScreenNumber));
        if (line->fields.size() < 6 || !isNumber(screen)) {
            issues.push_back(issue(
                true, index, kPupScreensFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The screen %1 needs a number and at least 6 "
                                                "columns: PUP leaves it out."),
                              screen)));
            continue;
        }
        screens.insert(screen);
        const std::string& mode = line->field(kScreenMode);
        if (std::none_of(pupScreenModes().begin(), pupScreenModes().end(),
                         [&](std::string_view known) {
                             return sameNameIgnoringCase(std::string(known), mode);
                         }) &&
            !sameNameIgnoringCase(mode, "ForceHide") && !sameNameIgnoringCase(mode, "Disable") &&
            !sameNameIgnoringCase(mode, "JavaScript")) {
            issues.push_back(issue(
                false, index, kPupScreensFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The screen %1 has the mode %2, which PUP does "
                                                "not know: it is off."),
                              screen, mode)));
        }
        const std::string& background = line->field(kScreenPlaylist);
        if (!background.empty() && !playlists.count(lower(background))) {
            issues.push_back(issue(
                false, index, kPupScreensFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The screen %1 shows the playlist %2, which the "
                                                "pack does not have."),
                              screen, background)));
        }
    }

    std::map<std::string, std::size_t> seen;
    for (const auto& [index, line] : rowsOf(pack.triggers)) {
        const std::string id = trim(line->field(kTriggerId));
        const std::string trigger = trim(line->field(kTriggerTrigger));
        const std::string screen = trim(line->field(kTriggerScreen));
        const std::string playlist = line->field(kTriggerPlaylist);
        const std::string file = line->field(kTriggerFile);
        const std::string action = trim(line->field(kTriggerAction));
        if (line->fields.size() < 13) {
            issues.push_back(issue(
                true, index, kPupTriggersFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The trigger %1 has fewer than 13 columns: PUP "
                                                "leaves it out."),
                              id)));
            continue;
        }
        if (number(line->field(kTriggerActive), 0) != 1) {
            continue;
        }
        if (!screens.count(screen)) {
            issues.push_back(issue(
                false, index, kPupTriggersFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The trigger %1 plays on screen %2, which "
                                                "screens.pup does not have."),
                              id, screen)));
        }
        if (trigger.empty()) {
            issues.push_back(issue(
                false, index, kPupTriggersFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The trigger %1 has no trigger: nothing fires "
                                                "it."),
                              id)));
        } else {
            const std::string key = screen + "/" + lower(trigger);
            if (const auto found = seen.find(key); found != seen.end()) {
                issues.push_back(issue(
                    false, index, kPupTriggersFile,
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "The trigger %1 fires on %2 as another on "
                                                    "the same screen does: both play."),
                                  id, trigger)));
            } else {
                seen.emplace(key, index);
            }
        }
        // PlaySSF and CustomFunc use the playlist and file columns for other things.
        if (sameNameIgnoringCase(action, "PlaySSF") || sameNameIgnoringCase(action, "CustomFunc") ||
            playlist.empty()) {
            continue;
        }
        if (!playlists.count(lower(playlist))) {
            issues.push_back(issue(
                true, index, kPupTriggersFile,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "The trigger %1 plays from the playlist %2, which "
                                                "the pack does not have: PUP leaves it out."),
                              id, playlist)));
            continue;
        }
        if (!file.empty()) {
            const std::vector<std::string> files = pupPlaylistFiles(pack, playlist);
            if (std::none_of(files.begin(), files.end(), [&](const std::string& name) {
                    return sameNameIgnoringCase(name, file);
                })) {
                issues.push_back(issue(
                    true, index, kPupTriggersFile,
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "The trigger %1 plays %2, which the "
                                                    "playlist %3 does not have: PUP leaves it "
                                                    "out."),
                                  id, file, playlist)));
            }
        }
    }
    return issues;
}

} // namespace ppucconfig::runtime
