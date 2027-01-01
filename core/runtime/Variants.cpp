#include "runtime/Variants.h"

#include <algorithm>
#include <cctype>
#include <set>

#include "model/IniPages.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"

namespace ppucconfig::runtime {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

// The variant's own keys of its component, which never reach a game folder's settings.
bool isVariantOwnKey(const std::string& key)
{
    return key == "title" || key == "enabled" || key == "notes" || key == kExcludeFiles;
}

// Lays `over` onto `into`: maps member by member, anything else replaced.
void layOver(Value& into, const Value& over)
{
    if (!into.isMap() || !over.isMap()) {
        into = over;
        return;
    }
    for (const Value::Member& member : over.members()) {
        if (Value* existing = into.find(member.first); existing && existing->isMap() &&
                                                       member.second.isMap()) {
            layOver(*existing, member.second);
        } else {
            into.set(member.first, member.second);
        }
    }
}

} // namespace

std::string variantFilesPrefix(const std::string& variantId)
{
    return std::string(kVariantFilesFolder) + variantId + "/";
}

bool isGameFile(const std::string& path)
{
    auto startsWith = [&](const char* prefix) { return path.rfind(prefix, 0) == 0; };
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string b2s = ".directb2s";
    return startsWith("pinmame/") || startsWith("pup/") || startsWith("scoreboard/") ||
           (lower.size() > b2s.size() && lower.compare(lower.size() - b2s.size(), b2s.size(), b2s) == 0);
}

bool isVariantIniKey(std::string_view section, std::string_view key)
{
    // The game and its card in the start menu.
    if (section == "Game" || section == "Menu") {
        return true;
    }
    // Where the ROM, PinMAME and the rules are; the pause between songs.
    if (section == "Paths") {
        return key == "Rom" || key == "PinmamePath" || key == "Rules" || key == "MusicGapMs";
    }
    // The ROM's packs and their settings, the rules engine, the ROM's NVRAM.
    if (section == "Runtime") {
        static const std::vector<std::string_view> keys = {
            "Rules",         "AltColor",   "SerumTimeout", "SerumSkipFrames",
            "SerumResolution", "PUP",      "AltSound",     "AltSoundMode",
            "AltSoundFolder", "PUPFolder", "PUPSound",     "B2S", "B2SSegmentAngleDegrees",
            "B2SSegmentGlow", "B2SSegmentSmoothing", "Scorbit",  "NvramSave"};
        return std::find(keys.begin(), keys.end(), key) != keys.end();
    }
    // How the game sounds: its levels, its music, its speech. The sound card's rate is the
    // machine's.
    if (section == "Audio") {
        return key != "Rate";
    }
    if (section == "Speech" || section == "Attract") {
        return true;
    }
    // How a game uses the backbox screen: a virtual DMD on it is the original ROM's, a custom
    // game shows its scoreboard there instead. The screen itself is the machine's ([Translite]).
    return section == "VirtualDMD";
}

namespace {

// A key the machine held that is a variant's now (a project from before it moved): into every
// variant that does not set it, so that each game keeps what it had, then off the machine.
void moveVariantIniKeys(Game& game)
{
    Value* machineIni = game.game().fields.find(kGameIni);
    if (!machineIni || !machineIni->isMap()) {
        return;
    }
    std::vector<std::pair<std::string, std::string>> moved;
    for (const Value::Member& section : machineIni->members()) {
        if (!section.second.isMap()) {
            continue;
        }
        for (const Value::Member& entry : section.second.members()) {
            if (isVariantIniKey(section.first, entry.first)) {
                moved.emplace_back(section.first, entry.first);
            }
        }
    }
    if (moved.empty()) {
        return;
    }
    for (Component& component : game.components()) {
        if (component.kind != ComponentKind::Variant) {
            continue;
        }
        for (const auto& [section, key] : moved) {
            const std::string path = std::string(kGameIni) + "." + section + "." + key;
            if (!model::fieldAt(component.fields, path)) {
                model::setFieldAt(component.fields, path,
                                  *machineIni->find(section)->find(key));
            }
        }
    }
    for (const auto& [section, key] : moved) {
        Value* entries = machineIni->find(section);
        entries->remove(key);
        if (entries->members().empty()) {
            machineIni->remove(section);
        }
    }
}

// The music list the machine held (a project from before it was a game's): into every variant
// that has none of its own, then off the machine. Its files stay the machine's shared files.
void moveMusic(Game& game)
{
    Value& machine = game.game().fields;
    const Value* music = machine.find(kGameMusic);
    if (!music) {
        return;
    }
    for (Component& component : game.components()) {
        if (component.kind == ComponentKind::Variant && !component.fields.find(kGameMusic)) {
            component.fields.set(kGameMusic, *music);
        }
    }
    machine.remove(kGameMusic);
}

} // namespace

const std::vector<std::string>& variantIoBoardsKeys()
{
    static const std::vector<std::string> keys = {"switchGroups", "coilGiMappings", "mechs"};
    return keys;
}

std::vector<const Component*> variants(const Game& game)
{
    return game.ofKind(ComponentKind::Variant);
}

const Component* defaultVariant(const Game& game)
{
    const std::vector<const Component*> all = variants(game);
    for (const Component* variant : all) {
        if (game.isActive(*variant)) {
            return variant;
        }
    }
    return all.empty() ? nullptr : all.front();
}

bool inVariant(const Component& component, const std::string& variantId)
{
    switch (component.kind) {
    case ComponentKind::Variant:
        return component.id == variantId;
    case ComponentKind::DipSwitch: {
        const Value* variant = component.fields.find("variant");
        return !variant || !variant->isString() || variant->text().empty() ||
               variant->text() == variantId;
    }
    case ComponentKind::Rule:
    case ComponentKind::Slide:
    case ComponentKind::PwmEffect:
    case ComponentKind::LedEffect: {
        const Value* named = component.fields.find("variants");
        if (!named || !named->isList() || named->items().empty()) {
            return true;
        }
        return std::any_of(named->items().begin(), named->items().end(),
                           [&](const Value& item) { return item.text() == variantId; });
    }
    default:
        return true;
    }
}

std::string ruleRole(const Component& rule)
{
    return model::textField(rule.fields, "role") == kRuleGame ? kRuleGame : kRuleEffect;
}

bool ruleRunsIn(const Game& game, const Component& rule, const std::string& variantId)
{
    if (!inVariant(rule, variantId)) {
        return false;
    }
    if (ruleRole(rule) != kRuleGame) {
        return true;
    }
    const Component* variant = game.find(variantId);
    return !variant || variant->kind != ComponentKind::Variant || variantEngine(*variant) == "script";
}

void ensureRuleRoles(Game& game)
{
    const std::vector<const Component*> all = variants(game);
    std::vector<std::pair<std::string, bool>> scripted;
    for (const Component* variant : all) {
        scripted.emplace_back(variant->id, variantEngine(*variant) == "script");
    }
    for (Component& rule : game.components()) {
        if (rule.kind != ComponentKind::Rule || !model::textField(rule.fields, "role").empty()) {
            continue;
        }
        bool any = false;
        bool allScript = true;
        for (const auto& [id, script] : scripted) {
            if (inVariant(rule, id)) {
                any = true;
                allScript = allScript && script;
            }
        }
        rule.fields.set("role", Value::string(any && allScript ? kRuleGame : kRuleEffect));
    }
}

std::optional<int64_t> variantNumber(const Component& led, const std::string& variantId)
{
    const Value* named = led.fields.find("numberVariants");
    const Value* number = led.fields.find("variantNumber");
    if (variantId.empty() || !named || !named->isList() || !number || !number->isScalar() ||
        number->text().empty()) {
        return std::nullopt;
    }
    const bool in = std::any_of(named->items().begin(), named->items().end(),
                                [&](const Value& item) { return item.text() == variantId; });
    if (!in) {
        return std::nullopt;
    }
    return model::intField(led.fields, "variantNumber");
}

std::set<std::string> excludedFiles(const Game& game, const std::string& variantId)
{
    std::set<std::string> paths;
    const Component* variant = game.find(variantId);
    if (!variant || variant->kind != ComponentKind::Variant) {
        return paths;
    }
    const Value* list = variant->fields.find(kExcludeFiles);
    for (const Value& item : list && list->isList() ? list->items() : std::vector<Value>()) {
        if (item.isScalar() && !item.text().empty()) {
            paths.insert(item.text());
        }
    }
    return paths;
}

Game resolveVariant(const Game& game, const std::string& variantId)
{
    Game resolved = game;
    if (const Component* variant = game.find(variantId);
        variant && variant->kind == ComponentKind::Variant) {
        Value& fields = resolved.game().fields;
        for (const Value::Member& member : variant->fields.members()) {
            if (isVariantOwnKey(member.first)) {
                continue;
            }
            if (Value* existing = fields.find(member.first)) {
                layOver(*existing, member.second);
            } else {
                fields.set(member.first, member.second);
            }
        }
    }
    std::vector<Component>& components = resolved.components();
    components.erase(std::remove_if(components.begin(), components.end(),
                                    [&](const Component& component) {
                                        return component.kind == ComponentKind::Variant ||
                                               !inVariant(component, variantId) ||
                                               (component.kind == ComponentKind::Rule &&
                                                !ruleRunsIn(game, component, variantId));
                                    }),
                     components.end());
    // The files: the machine's shared ones the variant does not leave out, and the variant's own
    // at their place, over the machine's of the same name; other variants' are left out.
    const std::string own = variantFilesPrefix(variantId);
    const std::set<std::string> excluded = excludedFiles(game, variantId);
    std::vector<model::Asset> assets;
    std::vector<model::Asset> variantFiles;
    for (const model::Asset& asset : game.assets()) {
        if (asset.path.rfind(kVariantFilesFolder, 0) != 0) {
            if (!excluded.count(asset.path)) {
                assets.push_back(asset);
            }
        } else if (!variantId.empty() && asset.path.rfind(own, 0) == 0) {
            model::Asset placed = asset;
            placed.path = asset.path.substr(own.size());
            variantFiles.push_back(std::move(placed));
        }
    }
    // The kit add-ons the variant names, from the project's (project/media/addons/<name>/) into
    // its game folder's addons/<name>/, where ppuc loads them.
    if (const Component* variant = game.find(variantId)) {
        const Value* gameYaml = variant->fields.find(kGameGameYaml);
        const Value* addons = gameYaml ? gameYaml->find("kitAddons") : nullptr;
        for (const Value& name : addons && addons->isList() ? addons->items() : std::vector<Value>()) {
            if (!name.isScalar() || name.text().empty() || name.text().find('/') != std::string::npos ||
                name.text().find('.') != std::string::npos) {
                continue;
            }
            const std::string from = std::string(kKitAddonsFolder) + name.text() + "/";
            for (const model::Asset& asset : game.assets()) {
                if (asset.path.rfind(from, 0) == 0) {
                    model::Asset placed = asset;
                    placed.path = "addons/" + asset.path.substr(std::string(kKitAddonsFolder).size());
                    variantFiles.push_back(std::move(placed));
                }
            }
        }
    }
    for (model::Asset& file : variantFiles) {
        assets.erase(std::remove_if(assets.begin(), assets.end(),
                                    [&](const model::Asset& a) { return a.path == file.path; }),
                     assets.end());
        assets.push_back(std::move(file));
    }
    resolved.assets() = std::move(assets);

    // What is left is in this game: the DIP switches lose the variant they belonged to, and an
    // LED this variant gives a number of its own takes it.
    for (Component& component : components) {
        if (component.kind == ComponentKind::DipSwitch) {
            component.fields.remove("variant");
        } else if (component.kind == ComponentKind::Led) {
            if (std::optional<int64_t> number = variantNumber(component, variantId)) {
                component.fields.set("number", Value::integer(*number));
            }
        }
    }
    return resolved;
}

Game resolveDefault(const Game& game)
{
    const Component* variant = defaultVariant(game);
    return resolveVariant(game, variant ? variant->id : std::string());
}

std::vector<text::Message> dropObsoleteIniKeys(Game& game, bool* removed)
{
    std::vector<text::Message> said;
    if (removed) {
        *removed = false;
    }
    auto clean = [&](Component& component) {
        Value* ini = component.fields.find(kGameIni);
        if (!ini || !ini->isMap()) {
            return;
        }
        std::vector<std::pair<std::string, std::string>> gone;
        for (const Value::Member& section : ini->members()) {
            if (!section.second.isMap()) {
                continue;
            }
            for (const Value::Member& entry : section.second.members()) {
                if (model::isObsoleteIniKey(section.first, entry.first)) {
                    gone.emplace_back(section.first, entry.first);
                }
            }
        }
        for (const auto& [section, key] : gone) {
            Value* entries = ini->find(section);
            const std::string text =
                entries->find(key)->isScalar() ? entries->find(key)->text() : std::string();
            if (!text.empty()) {
                const bool rom = section == "Paths" && key == "Rom";
                const bool serial = section == "Paths" && key == "Serial";
                const std::string target = rom ? std::string(kGameIni) + ".Game.Rom"
                                                : std::string(kGameIoBoards) + ".serialPort";
                const Value* existing =
                    (rom || serial) ? model::fieldAt(serial ? game.game().fields
                                                            : component.fields,
                                                     target)
                                    : nullptr;
                const bool free = (rom || serial) &&
                                  (!existing || !existing->isScalar() ||
                                   existing->text().empty() || existing->text() == "dummy");
                if (free) {
                    model::setFieldAt(serial ? game.game().fields : component.fields, target,
                                      Value::string(text));
                    said.push_back(text::message(
                        rom ? QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "[Paths] Rom %1 is [Game] Rom now")
                            : QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "[Paths] Serial %1 is the machine's serial port "
                                                "now (io-boards.yaml)"),
                        text));
                } else {
                    said.push_back(text::message(
                        QT_TRANSLATE_NOOP("ppucconfig::core",
                                          "[%1] %2 = %3 is dropped: the PPUC package's folders "
                                          "say where the game's files are"),
                        section, key, text));
                }
            }
            entries->remove(key);
            if (removed) {
                *removed = true;
            }
            if (entries->members().empty()) {
                ini->remove(section);
            }
        }
    };
    clean(game.game());
    for (Component& component : game.components()) {
        if (component.kind == ComponentKind::Variant) {
            clean(component);
        }
    }
    return said;
}

std::string ensureVariant(Game& game)
{
    if (const Component* existing = defaultVariant(game)) {
        const std::string id = existing->id;
        moveVariantIniKeys(game);
        moveMusic(game);
        ensureRuleRoles(game);
        return id;
    }
    Value& machine = game.game().fields;
    Value fields = Value::map();

    // ppuc.ini: the game's keys, section by section; a section left empty goes.
    if (Value* ini = machine.find(kGameIni); ini && ini->isMap()) {
        Value variantIni = Value::map();
        std::vector<std::string> emptied;
        for (Value::Member& section : ini->members()) {
            if (!section.second.isMap()) {
                continue;
            }
            Value moved = Value::map();
            std::vector<std::string> keys;
            for (const Value::Member& entry : section.second.members()) {
                if (isVariantIniKey(section.first, entry.first)) {
                    moved.set(entry.first, entry.second);
                    keys.push_back(entry.first);
                }
            }
            for (const std::string& key : keys) {
                section.second.remove(key);
            }
            if (!moved.members().empty()) {
                variantIni.set(section.first, std::move(moved));
            }
            if (section.second.members().empty()) {
                emptied.push_back(section.first);
            }
        }
        for (const std::string& section : emptied) {
            ini->remove(section);
        }
        fields.set(kGameIni, std::move(variantIni));
    }
    if (!fields.find(kGameIni)) {
        fields.set(kGameIni, Value::map());
    }
    Value* variantIni = fields.find(kGameIni);
    if (!model::fieldAt(*variantIni, "Game.Engine")) {
        Value* section = variantIni->find("Game");
        if (!section) {
            variantIni->set("Game", Value::map());
            section = variantIni->find("Game");
        }
        section->set("Engine", Value::string("pinmame"));
    }

    // game.yaml: all of it.
    if (Value* gameYaml = machine.find(kGameGameYaml)) {
        fields.set(kGameGameYaml, *gameYaml);
        machine.remove(kGameGameYaml);
    } else {
        fields.set(kGameGameYaml, Value::map());
    }

    // The music list; its files stay the machine's shared files.
    if (const Value* music = machine.find(kGameMusic)) {
        fields.set(kGameMusic, *music);
        machine.remove(kGameMusic);
    }

    // io-boards.yaml: the switch groups, the coil-GI mappings and the mechs.
    if (Value* ioBoards = machine.find(kGameIoBoards); ioBoards && ioBoards->isMap()) {
        Value moved = Value::map();
        for (const std::string& key : variantIoBoardsKeys()) {
            if (const Value* value = ioBoards->find(key)) {
                moved.set(key, *value);
                ioBoards->remove(key);
            }
        }
        if (!moved.members().empty()) {
            fields.set(kGameIoBoards, std::move(moved));
        }
    }

    Component& variant = game.add(ComponentKind::Variant, std::move(fields));
    const std::string id = variant.id;
    // The game's files are the variant's: its ROM and packs, its backglass, its scoreboard.
    for (model::Asset& asset : game.assets()) {
        if (!model::isProjectMedia(asset.path) && isGameFile(asset.path)) {
            asset.path = variantFilesPrefix(id) + asset.path;
        }
    }
    for (Component& component : game.components()) {
        if (component.kind == ComponentKind::DipSwitch) {
            component.fields.set("variant", Value::string(id));
        }
    }
    ensureRuleRoles(game);
    return id;
}

std::string variantEngine(const Component& variant)
{
    const Value* engine = model::fieldAt(variant.fields, "ini.Game.Engine");
    return engine && engine->isScalar() && engine->text() == "script" ? "script" : "pinmame";
}

std::string variantRom(const Component& variant)
{
    const Value* rom = model::fieldAt(variant.fields, "ini.Game.Rom");
    return rom && rom->isScalar() ? rom->text() : std::string();
}

} // namespace ppucconfig::runtime
