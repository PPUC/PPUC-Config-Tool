#include "runtime/GameFolderImport.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>

#include "io/Ini.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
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

// Numbers to IDs.
using NumberMap = std::map<int64_t, std::string>;

std::optional<int64_t> numberOf(const Value& fields, const char* key = "number")
{
    const Value* field = fields.find(key);
    return field ? field->toInteger() : std::nullopt;
}

class WiringImport {
public:
    WiringImport(Game& game, std::vector<std::string>& messages)
        : m_game(game),
          m_messages(messages)
    {
    }

    // io-boards.yaml into components; the game blocks it carries into `gameYaml`.
    void run(const Value& document, Value& gameYaml)
    {
        Value ioBoards = Value::map();
        for (const Value::Member& member : document.members()) {
            if (isGameBlock(member.first)) {
                gameYaml.set(member.first, member.second);
                continue;
            }
            if (takesComponents(member.first, member.second)) {
                ioBoards.set(member.first, Value());
            } else {
                ioBoards.set(member.first, member.second);
            }
        }
        if (!gameYaml.isEmpty()) {
            m_messages.push_back(std::string("the game blocks in ") + kIoBoardsFile +
                                 " (tilt, ballSave, emGame, kit) now go to " + kGameFile);
        }
        m_game.game().fields.set(kGameIoBoards, std::move(ioBoards));

        // Boards first: everything else refers to them.
        if (const Value* list = document.find("boards"); list && list->isList()) {
            for (const Value& item : list->items()) {
                addUnique(ComponentKind::Board, item, m_boards, "boards");
            }
        }
        if (const Value* list = document.find("switches"); list && list->isList()) {
            for (const Value& item : list->items()) {
                addUnique(ComponentKind::Switch, withBoard(item), m_switches, "switches");
            }
        }
        if (const Value* matrix = document.find("switchMatrix"); matrix && matrix->isMap()) {
            importMatrix(*matrix, ComponentKind::SwitchMatrix, ComponentKind::MatrixSwitch,
                         "switches", &m_switches);
        }
        if (const Value* matrix = document.find("lampMatrix"); matrix && matrix->isMap()) {
            importMatrix(*matrix, ComponentKind::LampMatrix, ComponentKind::MatrixLamp, "lamps",
                         nullptr);
        }
        if (const Value* list = document.find("dipSwitches"); list && list->isList()) {
            for (const Value& item : list->items()) {
                if (item.isMap()) {
                    m_game.add(ComponentKind::DipSwitch, item);
                }
            }
        }
        if (const Value* list = document.find("ledStripes"); list && list->isList()) {
            for (const Value& item : list->items()) {
                importLedString(item);
            }
        }
        if (const Value* list = document.find("pwmOutput"); list && list->isList()) {
            for (const Value& item : list->items()) {
                importOutput(item);
            }
        }
        linkOutputSwitches();
    }

    // game.yaml's switch and coil numbers as references where the project has the device.
    void linkGameBlocks(Value& gameYaml) const
    {
        // Coils by number, where exactly one output has it.
        std::map<int64_t, std::vector<std::string>> outputs;
        for (const Component* output : m_game.ofKind(ComponentKind::Output)) {
            if (const std::optional<int64_t> number = numberOf(output->fields)) {
                outputs[*number].push_back(output->id);
            }
        }
        auto link = [&](Value& field, ComponentKind target) {
            const std::optional<int64_t> number = field.toInteger();
            if (!number || field.isString()) {
                return;
            }
            if (target == ComponentKind::Output) {
                const auto it = outputs.find(*number);
                if (it != outputs.end() && it->second.size() == 1) {
                    field = Value::string(it->second.front());
                }
                return;
            }
            const auto it = m_switches.find(*number);
            if (it != m_switches.end()) {
                field = Value::string(it->second);
            }
        };
        for (const GameBlockReference& reference : gameBlockReferences()) {
            Value* field = &gameYaml;
            for (const std::string& part : reference.path) {
                field = field && field->isMap() ? field->find(part) : nullptr;
            }
            if (!field) {
                continue;
            }
            if (field->isList()) {
                for (Value& item : field->items()) {
                    link(item, reference.target);
                }
            } else {
                link(*field, reference.target);
            }
        }
    }

private:
    static bool takesComponents(const std::string& key, const Value& value)
    {
        if (key == "switchMatrix" || key == "lampMatrix") {
            return value.isMap();
        }
        const std::vector<std::string>& sections = componentSections();
        return value.isList() && std::find(sections.begin(), sections.end(), key) != sections.end();
    }

    // The entry with its board number as the board's ID, where the board is configured.
    Value withBoard(const Value& item) const
    {
        Value fields = item;
        if (const std::optional<int64_t> board = numberOf(item, "board")) {
            const auto it = m_boards.find(*board);
            if (it != m_boards.end()) {
                fields.set("board", Value::string(it->second));
            }
        }
        return fields;
    }

    Component* addUnique(ComponentKind kind, Value fields, NumberMap& numbers,
                         const std::string& section)
    {
        if (!fields.isMap()) {
            m_messages.push_back(section + ": an entry that is not a map was left out");
            return nullptr;
        }
        const std::optional<int64_t> number = numberOf(fields);
        Component& component = m_game.add(kind, std::move(fields));
        if (number && !numbers.emplace(*number, component.id).second) {
            m_messages.push_back(section + ": number " + std::to_string(*number) +
                                 " is used twice");
        }
        return &component;
    }

    // Lists of an entry made of child components: the list becomes a null field in its place,
    // and each item a child naming the parent under `parentKey`.
    void importChildren(Value& parentFields, const std::string& parentId, const char* listKey,
                        ComponentKind kind, const char* parentKey, const char* ledRole = nullptr)
    {
        Value* list = parentFields.find(listKey);
        if (!list || !list->isList()) {
            return;
        }
        for (const Value& item : list->items()) {
            if (!item.isMap()) {
                m_messages.push_back(std::string(listKey) +
                                     ": an entry that is not a map was left out");
                continue;
            }
            Value fields = Value::map();
            fields.set(parentKey, Value::string(parentId));
            if (ledRole) {
                fields.set("ledRole", Value::string(ledRole));
            }
            for (const Value::Member& member : item.members()) {
                fields.set(member.first, member.second);
            }
            m_game.add(kind, std::move(fields));
        }
        *list = Value();
    }

    void importMatrix(const Value& matrix, ComponentKind matrixKind, ComponentKind childKind,
                      const char* listKey, NumberMap* numbers)
    {
        Value fields = withBoard(matrix);
        const std::string id = model::newUuid();
        const std::optional<int64_t> board = numberOf(matrix, "board");
        if (Value* list = fields.find(listKey); list && list->isList()) {
            for (const Value& item : list->items()) {
                if (!item.isMap()) {
                    continue;
                }
                Value child = Value::map();
                child.set("matrix", Value::string(id));
                for (const Value::Member& member : item.members()) {
                    // The matrix's own board, written by config-tool on every matrix switch, is
                    // the matrix's to say.
                    if (member.first == "board" && board && member.second.toInteger() == board) {
                        child.set("board", Value());
                    } else {
                        child.set(member.first, member.second);
                    }
                }
                const std::optional<int64_t> number = numberOf(child);
                Component& component = m_game.add(childKind, std::move(child));
                if (numbers && number && !numbers->emplace(*number, component.id).second) {
                    m_messages.push_back(std::string(listKey) + " of the matrix: number " +
                                         std::to_string(*number) + " is used twice");
                }
            }
            *list = Value();
        }
        m_game.add(matrixKind, std::move(fields), id);
    }

    void importLedString(const Value& item)
    {
        if (!item.isMap()) {
            m_messages.push_back("ledStripes: an entry that is not a map was left out");
            return;
        }
        Value fields = withBoard(item);
        const std::string id = model::newUuid();
        importChildren(fields, id, "lamps", ComponentKind::Led, "string", "lamp");
        importChildren(fields, id, "flashers", ComponentKind::Led, "string", "flasher");
        importChildren(fields, id, "gi", ComponentKind::Led, "string", "gi");
        importChildren(fields, id, "effects", ComponentKind::LedEffect, "string");
        m_game.add(ComponentKind::LedString, std::move(fields), id);
    }

    void importOutput(const Value& item)
    {
        if (!item.isMap()) {
            m_messages.push_back("pwmOutput: an entry that is not a map was left out");
            return;
        }
        Value fields = withBoard(item);
        const std::string id = model::newUuid();
        importChildren(fields, id, "effects", ComponentKind::PwmEffect, "output");
        // Outputs share numbers: two lamps may light together (Trinity's start and buy-in).
        m_game.add(ComponentKind::Output, std::move(fields), id);
    }

    // An output's switch numbers as the IDs of the switches, where they are configured on a
    // board (a matrix switch never reaches a board's fast flip).
    void linkOutputSwitches()
    {
        std::set<std::string> direct;
        for (const Component* device : m_game.ofKind(ComponentKind::Switch)) {
            direct.insert(device->id);
        }
        auto link = [&](Value& field) {
            const std::optional<int64_t> number = field.toInteger();
            if (!number) {
                return;
            }
            const auto it = m_switches.find(*number);
            if (it != m_switches.end() && direct.count(it->second)) {
                field = Value::string(it->second);
            }
        };
        for (Component& output : m_game.components()) {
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

    Game& m_game;
    std::vector<std::string>& m_messages;
    NumberMap m_boards;
    // Direct and matrix switches, by number.
    NumberMap m_switches;
};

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
    Value gameYaml = Value::map();
    WiringImport wiringImport(game, messages);
    wiringImport.run(parsed.document, gameYaml);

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
    wiringImport.linkGameBlocks(gameYaml);

    Value ini = Value::map();
    if (const std::optional<std::string> text = source.read(kIniFile)) {
        ini = io::parseIni(*text);
    }
    Value& fields = game.game().fields;
    fields.set(kGameGameYaml, std::move(gameYaml));
    fields.set(kGameIni, std::move(ini));
    bool musicRead = false;
    if (const std::optional<std::string> text = source.read(kMusicTracksFile)) {
        const io::YamlParseResult tracks = io::parseYaml(*text);
        const Value* list = tracks.error.empty() && tracks.document.isMap()
                                ? tracks.document.find("tracks")
                                : nullptr;
        if (list && list->isList()) {
            fields.set(kGameMusic, *list);
            musicRead = true;
        } else {
            messages.push_back(std::string(kMusicTracksFile) +
                               " is not a list of tracks; kept as a file");
        }
    }

    // The slides, without the music credits the generator writes from the music again.
    bool slidesRead = false;
    if (const std::optional<std::string> text = source.read(kSlidesFile)) {
        const io::YamlParseResult parsed = io::parseYaml(*text);
        const Value* list = parsed.error.empty() && parsed.document.isMap()
                                ? parsed.document.find("slides")
                                : nullptr;
        if (list && list->isList()) {
            slidesRead = true;
            const std::vector<Value> credits = musicCreditSlides(game);
            int64_t weight = 0;
            for (const Value& entry : list->items()) {
                if (!entry.isMap()) {
                    continue;
                }
                const bool isCredit = std::any_of(credits.begin(), credits.end(), [&](const Value& c) {
                    return model::textField(c, "title") == model::textField(entry, "title") &&
                           model::textField(c, "text") == model::textField(entry, "text");
                });
                if (isCredit) {
                    continue;
                }
                weight += 100;
                Value slideFields = Value::map();
                slideFields.set("title", Value::string(model::textField(entry, "title")));
                slideFields.set("weight", Value::integer(weight));
                for (const char* key : {"image", "text"}) {
                    if (const std::string value = model::textField(entry, key); !value.empty()) {
                        slideFields.set(key, Value::string(value));
                    }
                }
                if (const Value* duration = entry.find("durationMs");
                    duration && duration->toInteger()) {
                    slideFields.set("durationMs", Value::integer(*duration->toInteger()));
                }
                if (const Value* markers = entry.find("markers"); markers && markers->isList()) {
                    slideFields.set("markers", *markers);
                }
                game.add(ComponentKind::Slide, std::move(slideFields));
            }
        } else {
            messages.push_back(std::string(kSlidesFile) + " has no list of slides; kept as a file");
        }
    }

    std::vector<std::string> files = source.files;
    std::sort(files.begin(), files.end());
    const std::string rulesPrefix = std::string(kRulesFolder) + "/";
    for (const std::string& file : files) {
        if (file == kIoBoardsFile || file == kGameFile || file == kIniFile ||
            (musicRead && file == kMusicTracksFile) || (slidesRead && file == kSlidesFile) ||
            isMachineState(file)) {
            continue;
        }
        const std::string ruleName = file.substr(std::min(file.size(), rulesPrefix.size()));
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
            source.files.push_back(
                io::utf8FromPath(std::filesystem::relative(it->path(), folder)));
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
    const std::string suffix = std::string("/") + kIoBoardsFile;
    for (const std::string& name : names) {
        const bool atTop = name == kIoBoardsFile;
        const bool below = name.size() > suffix.size() &&
                           name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
        if (!atTop && !below) {
            continue;
        }
        const auto level = static_cast<std::size_t>(std::count(name.begin(), name.end(), '/'));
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
