#include "project/VariantExport.h"

#include "project/AssetFields.h"

#include <cctype>
#include <set>

#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/Schema.h"
#include "project/AssetFields.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

namespace ppucconfig::project {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

std::string slug(const std::string& text)
{
    std::string result;
    bool dash = false;
    for (const unsigned char c : text) {
        if (std::isalnum(c) || c == '_') {
            if (dash && !result.empty()) {
                result += '-';
            }
            result += static_cast<char>(std::tolower(c));
            dash = false;
        } else {
            dash = true;
        }
    }
    return result;
}

const Component* variantOf(const Game& game, const std::string& id)
{
    const Component* variant = game.find(id);
    return variant && variant->kind == ComponentKind::Variant ? variant : nullptr;
}

} // namespace

std::string variantMenuTitle(const Game& game, const Component& variant)
{
    const std::string title = model::textField(variant.fields, "title");
    if (!title.empty()) {
        return title;
    }
    const std::string machine = game.title();
    if (runtime::variantEngine(variant) == "script") {
        return machine.empty() ? std::string("Custom Game") : machine + " (Custom Game)";
    }
    return machine.empty() ? runtime::variantRom(variant) : machine;
}

namespace {

std::string ownName(const Component& variant)
{
    std::string own = model::textField(variant.fields, "title");
    if (own.empty()) {
        own = runtime::variantEngine(variant) == "script" ? std::string("custom")
                                                          : runtime::variantRom(variant);
    }
    return slug(own);
}

} // namespace

std::string variantFolderName(const Game& game, const Component& variant)
{
    const std::string machine = slug(game.title());
    const std::string name = ownName(variant);
    if (machine.empty()) {
        return name.empty() ? std::string("game") : name;
    }
    return name.empty() || name == machine ? machine : machine + "-" + name;
}

std::string variantGameName(const Game& game, const Component& variant)
{
    const std::string name = ownName(variant);
    if (!name.empty()) {
        return name;
    }
    const std::string machine = slug(game.title());
    return machine.empty() ? std::string("game") : machine;
}

ExportResult exportVariant(const Game& game, const std::string& variantId,
                           const std::filesystem::path& target,
                           const std::optional<std::filesystem::path>& project)
{
    if (!variantOf(game, variantId)) {
        ExportResult result;
        result.setError(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "no such variant")));
        return result;
    }
    return exportForDistribution(runtime::resolveVariant(withAssetFields(game, variantId, project), variantId),
                                 target);
}

ExportResult exportStartMenu(const Game& game, const std::filesystem::path& gamesFolder,
                             std::vector<std::string>* folders,
                             const std::optional<std::filesystem::path>& project,
                             const runtime::PupLayout* pupLayout)
{
    ExportResult result;
    std::set<std::string> taken;
    int order = 0;
    for (const Component* variant : runtime::variants(game)) {
        if (!game.isActive(*variant)) {
            continue;
        }
        order += 10;
        std::string name = variantFolderName(game, *variant);
        for (int n = 2; !taken.insert(name).second; ++n) {
            name = variantFolderName(game, *variant) + "-" + std::to_string(n);
        }
        // The card: what the variant does not say, from the variant and its place.
        Game resolved = runtime::resolveVariant(withAssetFields(game, variant->id, project), variant->id);
        Value& fields = resolved.game().fields;
        if (!model::fieldAt(fields, "ini.Menu.Title")) {
            model::setFieldAt(fields, "ini.Menu.Title",
                              Value::string(variantMenuTitle(game, *variant)));
        }
        if (!model::fieldAt(fields, "ini.Menu.Order")) {
            model::setFieldAt(fields, "ini.Menu.Order", Value::plain(std::to_string(order)));
        }
        ExportResult one = exportForDistribution(resolved, gamesFolder / io::pathFromUtf8(name),
                                                 nullptr, pupLayout);
        for (PupPackExport& pack : one.pupPacks) {
            result.pupPacks.push_back(std::move(pack));
        }
        for (std::size_t i = 0; i < one.issueTexts.size(); ++i) {
            result.addIssue(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1: %2"), name,
                                          one.issueTexts[i]));
        }
        if (!one.ok) {
            result.setError(one.errorText);
            result.error = one.error;
            return result;
        }
        if (folders) {
            folders->push_back(name);
        }
    }
    if (taken.empty()) {
        result.setError(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "the project has no enabled variant")));
        return result;
    }
    result.ok = true;
    return result;
}

std::string sideLoadYaml(const Game& game, const Component& variant, const std::string& gameFolder)
{
    const Game resolved = runtime::resolveVariant(game, variant.id);
    // <table>.ppuc.yaml: the game, and the ROM name the table asks PinMAME for: the custom
    // game's own (a name of its own keeps its packs apart from the original's), else the ROM
    // variant's. The sound board the AltSound pack was recorded from: likewise.
    auto hardwareOf = [](const Value& fields) -> std::string {
        const Value* hardware = model::fieldAt(fields, "ini.Game.AltSoundHardware");
        return hardware && hardware->isScalar() ? hardware->text() : std::string();
    };
    Value sideLoad = Value::map();
    sideLoad.set("game", Value::string(gameFolder));
    std::string rom = runtime::variantRom(variant);
    std::string hardware = hardwareOf(resolved.game().fields);
    for (const Component* other : runtime::variants(game)) {
        if (runtime::variantEngine(*other) == "pinmame" && !runtime::variantRom(*other).empty()) {
            if (rom.empty()) {
                rom = runtime::variantRom(*other);
            }
            if (hardware.empty()) {
                hardware = hardwareOf(other->fields);
            }
            break;
        }
    }
    if (!rom.empty()) {
        sideLoad.set("rom", Value::plain(rom));
    }
    if (!hardware.empty()) {
        sideLoad.set("altsoundHardware", Value::plain(hardware));
    }
    if (const Value* coinDoor = model::fieldAt(game.game().fields, "ioBoards.coinDoorClosedSwitch");
        coinDoor && coinDoor->toInteger().value_or(0) != 0) {
        sideLoad.set("coinDoorClosedSwitch", Value::integer(*coinDoor->toInteger()));
    }
    return io::writeYaml(sideLoad);
}

ExportResult exportForVpx(const Game& game, const std::string& variantId,
                          const std::filesystem::path& table)
{
    ExportResult result;
    const Component* variant = variantOf(game, variantId);
    if (!variant || runtime::variantEngine(*variant) != "script") {
        result.setError(text::message(QT_TRANSLATE_NOOP(
            "ppucconfig::core", "only a custom game (engine script) plays in Visual Pinball X")));
        return result;
    }
    const std::string name = variantGameName(game, *variant);
    const std::filesystem::path folder = table.parent_path() / "ppuc" / io::pathFromUtf8(name);
    const Game resolved = runtime::resolveVariant(game, variantId);
    removeAuthoringFiles(folder);
    result = exportForDistribution(resolved, folder);
    if (!result.ok) {
        return result;
    }

    std::filesystem::path yaml = table.parent_path() / table.stem();
    yaml += ".ppuc.yaml";
    std::string error;
    if (!io::writeTextFile(yaml, sideLoadYaml(game, *variant, "ppuc/" + name), &error)) {
        result.ok = false;
        result.setError(text::literal(error));
    }
    return result;
}

} // namespace ppucconfig::project
