#include "runtime/Variants.h"

#include <algorithm>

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
    return key == "title" || key == "enabled" || key == "notes";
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

bool isVariantIniKey(std::string_view section, std::string_view key)
{
    // The game and its card in the start menu.
    if (section == "Game" || section == "Menu") {
        return true;
    }
    // Where the ROM, PinMAME and the rules are.
    if (section == "Paths") {
        return key == "Rom" || key == "PinmamePath" || key == "Rules";
    }
    // The ROM's packs and their settings, the rules engine, the ROM's NVRAM.
    if (section == "Runtime") {
        static const std::vector<std::string_view> keys = {
            "Rules",         "AltColor",   "SerumTimeout", "SerumSkipFrames",
            "SerumResolution", "PUP",      "AltSound",     "AltSoundMode",
            "AltSoundFolder", "PUPFolder", "B2S",          "B2SSegmentAngleDegrees",
            "B2SSegmentGlow", "B2SSegmentSmoothing", "NvramSave"};
        return std::find(keys.begin(), keys.end(), key) != keys.end();
    }
    if (section == "Audio") {
        return key == "RomVolume";
    }
    return false;
}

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
                                               !inVariant(component, variantId);
                                    }),
                     components.end());
    // What is left is in this game: the DIP switches lose the variant they belonged to.
    for (Component& component : components) {
        if (component.kind == ComponentKind::DipSwitch) {
            component.fields.remove("variant");
        }
    }
    return resolved;
}

Game resolveDefault(const Game& game)
{
    const Component* variant = defaultVariant(game);
    return resolveVariant(game, variant ? variant->id : std::string());
}

std::string ensureVariant(Game& game)
{
    if (const Component* existing = defaultVariant(game)) {
        return existing->id;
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
    for (Component& component : game.components()) {
        if (component.kind == ComponentKind::DipSwitch) {
            component.fields.set("variant", Value::string(id));
        }
    }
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
