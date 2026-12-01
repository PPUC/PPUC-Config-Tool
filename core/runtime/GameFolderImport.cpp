#include "runtime/GameFolderImport.h"

#include <algorithm>
#include <map>
#include <memory>

#include "io/Ini.h"
#include "io/Yaml.h"
#include "io/Utf8Path.h"
#include "io/Zip.h"
#include "runtime/RuntimePart.h"

namespace ppucconfig::runtime {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.compare(0, prefix.size(), prefix) == 0;
}

// Numbers to IDs, one map per kind.
using NumberMap = std::map<int64_t, std::string>;

void importSection(Game& game, const Value& list, ComponentKind kind, const NumberMap* boards,
                   NumberMap* numbers, std::vector<std::string>& messages, const char* section)
{
    if (!list.isList()) {
        return;
    }
    for (const Value& item : list.items()) {
        if (!item.isMap()) {
            messages.push_back(std::string(section) + ": an entry that is not a map was left out");
            continue;
        }
        Value fields = item;
        if (boards) {
            if (const Value* board = item.find("board")) {
                const auto it = board->toInteger() ? boards->find(*board->toInteger())
                                                   : boards->end();
                if (it != boards->end()) {
                    fields.set("board", Value::string(it->second));
                }
            }
        }
        Component& component = game.add(kind, std::move(fields));
        if (numbers) {
            if (const std::optional<int64_t> number =
                    item.find("number") ? item.find("number")->toInteger() : std::nullopt) {
                if (!numbers->emplace(*number, component.id).second) {
                    messages.push_back(std::string(section) + ": number " +
                                       std::to_string(*number) + " is used twice");
                }
            }
        }
    }
}

// An output's switch numbers as the IDs of the switches, where they are configured.
void linkSwitches(Game& game, const NumberMap& switches)
{
    auto link = [&](Value& field) {
        const std::optional<int64_t> number = field.toInteger();
        if (!number) {
            return;
        }
        const auto it = switches.find(*number);
        if (it != switches.end()) {
            field = Value::string(it->second);
        }
    };
    for (Component& output : game.components()) {
        if (output.kind != ComponentKind::Output) {
            continue;
        }
        if (Value* fastFlip = output.fields.find("fastFlipSwitch")) {
            link(*fastFlip);
        }
        if (Value* stops = output.fields.find("stopSwitches")) {
            for (Value& item : stops->items()) {
                link(item);
            }
        }
    }
}

std::string withoutLua(const std::string& name)
{
    return name.size() > 4 ? name.substr(0, name.size() - 4) : name;
}

// A rule's weight and title from config-tool's file name "0010-ball-save.lua".
void ruleFromFileName(const std::string& name, Value& fields)
{
    std::string stem = withoutLua(name);
    int64_t weight = 0;
    const std::size_t dash = stem.find('-');
    if (dash != std::string::npos && dash > 0 &&
        std::all_of(stem.begin(), stem.begin() + static_cast<std::ptrdiff_t>(dash),
                    [](char c) { return c >= '0' && c <= '9'; })) {
        weight = std::stoll(stem.substr(0, dash));
        stem = stem.substr(dash + 1);
    }
    std::replace(stem.begin(), stem.end(), '-', ' ');
    std::replace(stem.begin(), stem.end(), '_', ' ');
    fields.set("title", Value::string(stem));
    fields.set("weight", Value::integer(weight));
    fields.set("enabled", Value::boolean(true));
    fields.set("editorMode", Value::string("lua"));
    // The name it had, so that the folder ppuc loads keeps its order and names.
    fields.set("file", Value::string(name));
}

} // namespace

bool isMachineState(const std::string& path)
{
    return startsWith(path, "state/") || startsWith(path, "pinmame/nvram/") ||
           startsWith(path, "pinmame/cfg/") || startsWith(path, "pinmame/snap/") ||
           startsWith(path, "pinmame/sta/") || path == ".DS_Store" ||
           path.find("/.DS_Store") != std::string::npos || startsWith(path, "__MACOSX/");
}

ImportResult importGameFolder(const FolderSource& source)
{
    ImportResult result;
    const std::optional<std::string> wiring = source.read(kIoBoardsFile);
    if (!wiring) {
        result.messages.push_back(std::string("no ") + kIoBoardsFile + " in the folder");
        return result;
    }
    io::YamlParseResult parsed = io::parseYaml(*wiring);
    if (!parsed.error.empty() || !parsed.document.isMap()) {
        result.messages.push_back(std::string(kIoBoardsFile) + ": " +
                                  (parsed.error.empty() ? "not a map" : parsed.error));
        return result;
    }

    Game game;
    std::vector<std::string>& messages = result.messages;
    const Value& document = parsed.document;

    // The top level; the sections made of components keep their place as null members.
    Value ioBoards = Value::map();
    Value gameYaml = Value::map();
    for (const Value::Member& member : document.members()) {
        if (member.first == "boards" || member.first == "switches" ||
            member.first == "pwmOutput" || member.first == "ledStripes") {
            ioBoards.set(member.first, Value());
        } else if (isGameBlock(member.first)) {
            gameYaml.set(member.first, member.second);
        } else {
            ioBoards.set(member.first, member.second);
        }
    }
    if (!gameYaml.isEmpty()) {
        messages.push_back(std::string("the game blocks in ") + kIoBoardsFile +
                           " (tilt, ballSave, emGame, kit) now go to " + kGameFile);
    }

    // Boards and switches are referred to by number, so theirs are unique. Outputs are not: two
    // lamps may share a lamp number (Trinity's start and buy-in buttons light together).
    NumberMap boards;
    NumberMap switches;
    if (const Value* list = document.find("boards")) {
        importSection(game, *list, ComponentKind::Board, nullptr, &boards, messages, "boards");
    }
    if (const Value* list = document.find("switches")) {
        importSection(game, *list, ComponentKind::Switch, &boards, &switches, messages,
                      "switches");
    }
    if (const Value* list = document.find("pwmOutput")) {
        importSection(game, *list, ComponentKind::Output, &boards, nullptr, messages,
                      "pwmOutput");
    }
    if (const Value* list = document.find("ledStripes")) {
        importSection(game, *list, ComponentKind::LedString, &boards, nullptr, messages,
                      "ledStripes");
    }
    linkSwitches(game, switches);

    if (const std::optional<std::string> text = source.read(kGameFile)) {
        io::YamlParseResult gameParsed = io::parseYaml(*text);
        if (!gameParsed.error.empty() || !gameParsed.document.isMap()) {
            messages.push_back(std::string(kGameFile) + ": " +
                               (gameParsed.error.empty() ? "not a map" : gameParsed.error));
        } else {
            for (const Value::Member& member : gameParsed.document.members()) {
                if (gameYaml.find(member.first)) {
                    messages.push_back(member.first + " is in " + kIoBoardsFile + " and " +
                                       kGameFile + "; the one in " + kGameFile + " is kept");
                }
                gameYaml.set(member.first, member.second);
            }
        }
    }

    Value ini = Value::map();
    if (const std::optional<std::string> text = source.read(kIniFile)) {
        ini = io::parseIni(*text);
    }

    Value& fields = game.game().fields;
    fields.set(kGameIoBoards, std::move(ioBoards));
    fields.set(kGameGameYaml, std::move(gameYaml));
    fields.set(kGameIni, std::move(ini));

    std::vector<std::string> files = source.files;
    std::sort(files.begin(), files.end());
    const std::string rulesPrefix = std::string(kRulesFolder) + "/";
    for (const std::string& file : files) {
        if (file == kIoBoardsFile || file == kGameFile || file == kIniFile ||
            isMachineState(file)) {
            continue;
        }
        const std::string ruleName = file.substr(rulesPrefix.size());
        if (startsWith(file, rulesPrefix) && ruleName.find('/') == std::string::npos &&
            ruleName.size() > 4 && ruleName.substr(ruleName.size() - 4) == ".lua") {
            Value ruleFields = Value::map();
            ruleFromFileName(ruleName, ruleFields);
            Component& rule = game.add(ComponentKind::Rule, std::move(ruleFields));
            rule.attachments["lua"] = source.read(file).value_or(std::string());
            continue;
        }
        game.assets().push_back(source.asset(file));
    }

    result.game = std::move(game);
    return result;
}

ImportResult importGameFolder(const std::filesystem::path& folder)
{
    FolderSource source;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(folder, error), end; it != end;
         it.increment(error)) {
        if (error) {
            break;
        }
        if (it->is_regular_file()) {
            const std::u8string relative =
                std::filesystem::relative(it->path(), folder).generic_u8string();
            source.files.emplace_back(relative.begin(), relative.end());
        }
    }
    source.read = [folder](const std::string& name) {
        return io::readTextFile(folder / io::pathFromUtf8(name));
    };
    source.asset = [folder](const std::string& name) {
        model::Asset asset;
        asset.path = name;
        asset.sourceFile = folder / io::pathFromUtf8(name);
        return asset;
    };
    return importGameFolder(source);
}

ImportResult importZippedGameFolder(const std::filesystem::path& zip)
{
    auto reader = std::make_shared<io::ZipReader>(zip);
    if (!reader->isOpen()) {
        return {std::nullopt, {reader->error()}};
    }
    // The shallowest io-boards.yaml marks the game folder.
    std::string prefix;
    std::size_t depth = std::string::npos;
    const std::vector<std::string> names = reader->entryNames();
    for (const std::string& name : names) {
        const std::string suffix = std::string("/") + kIoBoardsFile;
        const bool atTop = name == kIoBoardsFile;
        const bool below = name.size() > suffix.size() &&
                           name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
        if (!atTop && !below) {
            continue;
        }
        const std::size_t level = static_cast<std::size_t>(std::count(name.begin(), name.end(), '/'));
        if (level < depth) {
            depth = level;
            prefix = atTop ? std::string() : name.substr(0, name.size() - suffix.size() + 1);
        }
    }
    FolderSource source;
    for (const std::string& name : names) {
        if (startsWith(name, prefix) && io::zipEntryIsSafe(name)) {
            source.files.push_back(name.substr(prefix.size()));
        }
    }
    source.read = [reader, prefix](const std::string& name) {
        return reader->contains(prefix + name) ? reader->read(prefix + name) : std::nullopt;
    };
    source.asset = [zip, prefix](const std::string& name) {
        model::Asset asset;
        asset.path = name;
        asset.sourceZip = zip;
        asset.sourceEntry = prefix + name;
        return asset;
    };
    return importGameFolder(source);
}

} // namespace ppucconfig::runtime
