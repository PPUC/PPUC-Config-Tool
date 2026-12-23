#include "runtime/GameFolderImport.h"
#include "runtime/Variants.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>

#include "edit/History.h"
#include "io/Ini.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "io/Zip.h"
#include "model/BoardHardware.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"
#include "vpx/TableImport.h"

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

// io-boards.yaml's lists, wherever they are. PHP's YAML writes an empty one as an empty map
// ("effects: {  }"), as config-tool's exports and the game folders made from them have it.
bool isListKey(const std::string& key)
{
    static const std::set<std::string> keys = {"boards",  "dipSwitches", "switches", "ledStripes",
                                               "cpuLedStripes", "pwmOutput", "lamps",     "flashers", "gi",
                                               "effects", "segments"};
    return keys.count(key) > 0;
}

// The document with such an empty map an empty list again.
void emptyListsAsLists(Value& value)
{
    if (value.isMap()) {
        for (Value::Member& member : value.members()) {
            if (isListKey(member.first) && member.second.isMap() &&
                member.second.members().empty()) {
                member.second = Value::list();
            } else {
                emptyListsAsLists(member.second);
            }
        }
    } else if (value.isList()) {
        for (Value& item : value.items()) {
            emptyListsAsLists(item);
        }
    }
}

class WiringImport {
public:
    WiringImport(Game& game, ImportResult& result)
        : m_game(game),
          m_result(result)
    {
    }

    // io-boards.yaml into components; the game blocks it carries into `gameYaml`.
    void run(const Value& original, Value& gameYaml)
    {
        Value document = original;
        emptyListsAsLists(document);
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
            m_result.add(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "the game blocks in %1 (tilt, ballSave, emGame, kit) "
                                  "now go to %2"),
                kIoBoardsFile, kGameFile));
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
                importLedString(item, "ledStripes");
            }
        }
        if (const Value* list = document.find("cpuLedStripes"); list && list->isList()) {
            for (const Value& item : list->items()) {
                importLedString(item, "cpuLedStripes");
            }
            // Strings on the PPUC/CPU: it is the bus master, unless the project says otherwise.
            if (!list->items().empty() &&
                model::busMaster(m_game) == model::BusMaster::Unknown) {
                model::setFieldAt(m_game.game().fields, "rs485.master", Value::plain("cpu"));
            }
        }
        if (const Value* list = document.find("pwmOutput"); list && list->isList()) {
            for (const Value& item : list->items()) {
                importOutput(item);
            }
        }
        linkOutputSwitches();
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
            m_result.add(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "%1: an entry that is not a map was left out"),
                              section));
            return nullptr;
        }
        const std::optional<int64_t> number = numberOf(fields);
        Component& component = m_game.add(kind, std::move(fields));
        if (number && !numbers.emplace(*number, component.id).second) {
            m_result.add(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1: number %2 is used twice"),
                              section, *number));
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
                m_result.add(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1: an entry that is not a map was left out"),
                                  listKey));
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
                    m_result.add(text::message(
                        QT_TRANSLATE_NOOP("ppucconfig::core",
                                          "%1 of the matrix: number %2 is used twice"),
                        listKey, *number));
                }
            }
            *list = Value();
        }
        m_game.add(matrixKind, std::move(fields), id);
    }

    void importLedString(const Value& item, const char* section)
    {
        if (!item.isMap()) {
            m_result.add(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "%1: an entry that is not a map was left out"),
                              section));
            return;
        }
        Value fields = withBoard(item);
        if (std::string(section) == "cpuLedStripes") {
            fields.set("board", Value::string(m_game.game().id));
        }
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
            m_result.add(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "%1: an entry that is not a map was left out"),
                              "pwmOutput"));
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
    ImportResult& m_result;
    NumberMap m_boards;
    // Direct and matrix switches, by number.
    NumberMap m_switches;
};

// A file of the folder that is not what it should be: yaml-cpp's error, or not a map.
text::Message notReadable(const char* file, const std::string& error)
{
    return error.empty()
        ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1: not a map"), file)
        : text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1: %2"), file, error);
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
        result.add(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "no %1 in the folder"),
                                 kIoBoardsFile));
        return result;
    }
    io::YamlParseResult parsed = io::parseYaml(*wiring);
    if (!parsed.error.empty() || !parsed.document.isMap()) {
        result.add(notReadable(kIoBoardsFile, parsed.error));
        return result;
    }

    Game game;
    Value gameYaml = Value::map();
    WiringImport wiringImport(game, result);
    wiringImport.run(parsed.document, gameYaml);

    if (const std::optional<std::string> text = source.read(kGameFile)) {
        io::YamlParseResult gameParsed = io::parseYaml(*text);
        if (!gameParsed.error.empty() || !gameParsed.document.isMap()) {
            result.add(notReadable(kGameFile, gameParsed.error));
        } else {
            for (const Value::Member& member : gameParsed.document.members()) {
                if (gameYaml.find(member.first)) {
                    result.add(text::message(
                        QT_TRANSLATE_NOOP("ppucconfig::core",
                                          "%1 is in %2 and %3; the one in %3 is kept"),
                        member.first, kIoBoardsFile, kGameFile));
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
            result.add(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not a list of tracks; kept as a file"),
                kMusicTracksFile));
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
            result.add(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "%1 has no list of slides; kept as a file"),
                kSlidesFile));
        }
    }

    // Where the devices are on the playfield: back into their positions, in the order the file
    // lists a number's devices (a lamp of two LEDs is two entries).
    bool playfieldRead = false;
    if (const std::optional<std::string> text = source.read(kPlayfieldFile)) {
        const io::YamlParseResult parsed = io::parseYaml(*text);
        if (parsed.error.empty() && parsed.document.isMap()) {
            playfieldRead = true;
            for (const vpx::DeviceKind kind : {vpx::DeviceKind::Switch, vpx::DeviceKind::Lamp,
                                               vpx::DeviceKind::Flasher, vpx::DeviceKind::Coil}) {
                const Value* list = parsed.document.find(vpx::kindKey(kind));
                for (const Value& entry : list && list->isList() ? list->items() : std::vector<Value>()) {
                    const Value* number = entry.isMap() ? entry.find("number") : nullptr;
                    const std::optional<double> x = entry.isMap() && entry.find("x") ? entry.find("x")->toDouble() : std::nullopt;
                    const std::optional<double> y = entry.isMap() && entry.find("y") ? entry.find("y")->toDouble() : std::nullopt;
                    if (!number || !number->toInteger() || !x || !y) {
                        continue;
                    }
                    for (Component& component : game.components()) {
                        if (vpx::deviceKind(component) == kind && !component.fields.find("playfield") &&
                            component.fields.find("number") &&
                            model::intField(component.fields, "number") == *number->toInteger()) {
                            component.fields.set("playfield", wizard::positionToValue({*x, *y}));
                            break;
                        }
                    }
                }
            }
        } else {
            result.add(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "%1 cannot be read; kept as a file"),
                kPlayfieldFile));
        }
    }

    std::vector<std::string> files = source.files;
    std::sort(files.begin(), files.end());
    const std::string rulesPrefix = std::string(kRulesFolder) + "/";
    for (const std::string& file : files) {
        if (file == kIoBoardsFile || file == kGameFile || file == kIniFile ||
            (musicRead && file == kMusicTracksFile) || (slidesRead && file == kSlidesFile) ||
            (playfieldRead && file == kPlayfieldFile) ||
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

    linkReferences(game);
    edit::addSegmentLeds(game);
    // A game folder is one game: the machine and its one variant (runtime/Variants.h).
    ensureVariant(game);
    for (text::Message& message : dropObsoleteIniKeys(game)) {
        result.add(std::move(message));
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
        ImportResult result;
        result.add(text::literal(reader->error()));
        return result;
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
