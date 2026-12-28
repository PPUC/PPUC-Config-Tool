#include "model/Schema.h"

#include <algorithm>
#include <set>

#include "model/LampMatrix.h"
#include "model/Lamps.h"
#include "model/Platforms.h"

namespace ppucconfig::model {

using value::Value;

namespace {

using K = ComponentKind;
using T = FieldType;

FieldSpec integer(std::string_view key, int64_t min, int64_t max)
{
    return {key, T::Integer, min, max};
}

FieldSpec text(std::string_view key)
{
    return {key, T::Text};
}

FieldSpec flag(std::string_view key)
{
    return {key, T::Flag};
}

FieldSpec boolean(std::string_view key)
{
    return {key, T::Boolean};
}

FieldSpec choice(std::string_view key, std::vector<std::string_view> choices, bool optional = false)
{
    FieldSpec spec{key, T::Choice};
    spec.choices = std::move(choices);
    spec.optional = optional;
    return spec;
}

FieldSpec reference(std::string_view key, ComponentKind target, bool optional = false)
{
    FieldSpec spec{key, T::Reference};
    spec.target = target;
    spec.optional = optional;
    return spec;
}

FieldSpec references(std::string_view key, ComponentKind target)
{
    FieldSpec spec{key, T::ReferenceList};
    spec.target = target;
    return spec;
}

FieldSpec port(DeviceUse use)
{
    FieldSpec spec{"port", T::Port};
    spec.use = use;
    return spec;
}

FieldSpec longText(std::string_view key)
{
    return {key, T::LongText};
}

FieldSpec custom(FieldSpec spec)
{
    spec.custom = true;
    return spec;
}

FieldSpec optionalInteger(std::string_view key, int64_t min, int64_t max)
{
    FieldSpec spec{key, T::Integer, min, max};
    spec.optional = true;
    return spec;
}

FieldSpec named(FieldSpec spec, const std::vector<std::pair<int64_t, std::string_view>>& names)
{
    spec.named = names;
    return spec;
}

// What fires an effect on the board itself, without the host: a switch or a lamp going to a
// value (libppuc's simpleTrigger). All three or none.
// Shown only while the field `key` has one of the values ("" for not set).
FieldSpec shownWhen(FieldSpec spec, std::string_view key, std::vector<std::string_view> values)
{
    spec.shownWhen = key;
    spec.shownValues = std::move(values);
    return spec;
}

// Shown only while the field `key` has none of the values.
FieldSpec shownUnless(FieldSpec spec, std::string_view key, std::vector<std::string_view> values)
{
    spec = shownWhen(std::move(spec), key, std::move(values));
    spec.shownUnless = true;
    return spec;
}

void triggerFields(std::vector<FieldSpec>& fields)
{
    fields.push_back(choice("simpleTrigger.source", {"switch", "lamp"}, true));
    // A trigger's number and value only with its source.
    fields.push_back(shownUnless(optionalInteger("simpleTrigger.number", kLowestSwitchNumber, 65535),
                                 "simpleTrigger.source", {""}));
    fields.push_back(shownUnless(optionalInteger("simpleTrigger.value", 0, 1), "simpleTrigger.source", {""}));
}

// An 8-bit level, shown as a percentage.
FieldSpec level(std::string_view key)
{
    FieldSpec spec{key, FieldType::Integer, 0, 255};
    spec.percent = true;
    return spec;
}

FieldSpec fromOne(FieldSpec spec)
{
    spec.oneBased = true;
    return spec;
}

FieldSpec important(FieldSpec spec)
{
    spec.tier = Tier::Important;
    return spec;
}

FieldSpec expert(FieldSpec spec)
{
    spec.tier = Tier::Expert;
    return spec;
}

FieldSpec authoring(FieldSpec spec)
{
    spec.authoring = true;
    return spec;
}

FieldSpec on(std::string_view page, FieldSpec spec)
{
    spec.page = page;
    if (spec.type == T::Reference || spec.type == T::ReferenceList) {
        spec.matrixSwitches = spec.target == K::Switch;
    }
    return spec;
}

FieldSpec integers(std::string_view key)
{
    return {key, T::IntegerList};
}

// game.yaml's blocks, as ppuc's src/game/GameConfigYaml.cpp reads them; the defaults are its
// own (GameConfig.h, PlayfieldAssist.h) and apply to what is not set.
std::vector<FieldSpec> gameBlockFields()
{
    const int64_t ms = 600000;
    const char* tilt = "tilt";
    const char* save = "ballSave";
    const char* em = "emGame";
    return {
        on(tilt, important(references("gameYaml.tilt.switches", K::Switch))),
        on(tilt, references("gameYaml.tilt.slamSwitches", K::Switch)),
        on(tilt, integer("gameYaml.tilt.warnings", 0, 20)),
        on(tilt, expert(integer("gameYaml.tilt.debounceMs", 0, ms))),
        on(tilt, expert(integer("gameYaml.tilt.warningBlankingMs", 0, ms))),
        on(tilt, integer("gameYaml.tilt.warningLamp", 0, 65535)),
        on(tilt, expert(integer("gameYaml.tilt.warningLampMs", 0, ms))),

        on(save, important(boolean("gameYaml.ballSave.enabled"))),
        on(save, important(integer("gameYaml.ballSave.seconds", 0, 600))),
        on(save, choice("gameYaml.ballSave.startOn",
                        {"shooterLane", "troughExit", "firstPlayfieldSwitch"}, true)),
        on(save, important(references("gameYaml.ballSave.drainSwitches", K::Switch))),
        on(save, reference("gameYaml.ballSave.kickCoil", K::Output, true)),
        on(save, expert(integer("gameYaml.ballSave.kickPulseMs", 0, 1000))),
        on(save, reference("gameYaml.ballSave.shooterLaneSwitch", K::Switch, true)),
        on(save, references("gameYaml.ballSave.playfieldSwitches", K::Switch)),
        on(save, integer("gameYaml.ballSave.lamp", 0, 65535)),
        on(save, integer("gameYaml.ballSave.maxSavesPerBall", 0, 255)),
        on(save, integers("gameYaml.ballSave.onlyOnBalls")),

        on(em, important(boolean("gameYaml.emGame.enabled"))),
        on(em, important(integer("gameYaml.emGame.ballsPerGame", 1, 10))),
        on(em, integer("gameYaml.emGame.ballCount", 1, 10)),
        on(em, integer("gameYaml.emGame.maxPlayers", 1, 8)),
        on(em, integer("gameYaml.emGame.addPlayerThroughBall", 1, 10)),
        on(em, flag("gameYaml.emGame.freePlay")),
        on(em, integer("gameYaml.emGame.creditsPerCoin", 0, 99)),
        on(em, integer("gameYaml.emGame.maxCredits", 0, 99)),
        on(em, important(reference("gameYaml.emGame.startSwitch", K::Switch, true))),
        on(em, references("gameYaml.emGame.coinSwitches", K::Switch)),
        on(em, reference("gameYaml.emGame.serviceCreditSwitch", K::Switch, true)),
        on(em, reference("gameYaml.emGame.gameOnCoil", K::Output, true)),
        on(em, reference("gameYaml.emGame.knockerCoil", K::Output, true)),
        on(em, expert(integer("gameYaml.emGame.knockerPulseMs", 0, 1000))),
        on(em, integer("gameYaml.emGame.gameOverLamp", 0, 65535)),
        on(em, integer("gameYaml.emGame.tiltLamp", 0, 65535)),
        on(em, integer("gameYaml.emGame.ballInPlayLamp", 0, 65535)),
        on(em, integer("gameYaml.emGame.shootAgainLamp", 0, 65535)),
        on(em, integer("gameYaml.emGame.matchLamp", 0, 65535)),
        on(em, integers("gameYaml.emGame.playerUpLamps")),
        on(em, integers("gameYaml.emGame.giStrings")),
        on(em, expert(integer("gameYaml.emGame.giOnLevel", 0, 8))),
        on(em, integer("gameYaml.emGame.scoreDigits", 1, 12)),
        on(em, expert(integer("gameYaml.emGame.bonusTimeoutMs", 0, ms))),
        on(em, expert(integer("gameYaml.emGame.gameOverHoldMs", 0, ms))),
        on(em, expert(integer("gameYaml.emGame.attractPageMs", 0, ms))),
        on(em, important(references("gameYaml.emGame.trough.switches", K::Switch))),
        on(em, important(reference("gameYaml.emGame.trough.kickCoil", K::Output, true))),
        on(em, expert(integer("gameYaml.emGame.trough.kickPulseMs", 0, 1000))),
        on(em, expert(integer("gameYaml.emGame.trough.settleMs", 0, ms))),
        on(em, expert(integer("gameYaml.emGame.trough.kickRetryMs", 0, ms))),
        on(em, expert(integer("gameYaml.emGame.trough.kickRetries", 0, 255))),
        on(em, important(reference("gameYaml.emGame.shooterLane.switch", K::Switch, true))),
        on(em, expert(integer("gameYaml.emGame.shooterLane.serveSettleMs", 0, ms))),
        on(em, expert(integer("gameYaml.emGame.shooterLane.launchTimeoutMs", 0, ms))),
        on(em, reference("gameYaml.emGame.tilt.inhibitSwitch", K::Switch, true)),
        on(em, flag("gameYaml.emGame.tilt.inhibitBetweenBalls")),
        on(em, boolean("gameYaml.emGame.tilt.giOff")),
        on(em, boolean("gameYaml.emGame.tilt.endsBallOnly")),
        on(em, boolean("gameYaml.emGame.tilt.slamEndsGame")),
        on(em, boolean("gameYaml.emGame.tilt.skipBonus")),
        on(em, boolean("gameYaml.emGame.tilt.extraBallSurvivesTilt")),
        on(em, expert(integer("gameYaml.emGame.tilt.recoverTimeoutMs", 0, ms))),
        on(em, integers("gameYaml.emGame.replay.thresholds")),
        on(em, boolean("gameYaml.emGame.replay.awardCredit")),
        on(em, boolean("gameYaml.emGame.replay.awardExtraBall")),
        on(em, boolean("gameYaml.emGame.match.enabled")),
        on(em, boolean("gameYaml.emGame.match.awardCredit")),
    };
}

// Common to everything: whether it takes part, and notes.
void common(std::vector<FieldSpec>& fields)
{
    fields.push_back(authoring(boolean("enabled")));
    fields.push_back(authoring(longText("notes")));
}

std::vector<FieldSpec> build(ComponentKind kind)
{
    std::vector<FieldSpec> fields;
    // The two wires of a device, for wiring.md: a switch's input and ground, an output's driver
    // and supply, a matrix switch's column and row.
    const FieldSpec cables = authoring({"cableColors", T::TextList});
    // Where a device sits on the playfield, 0 to 1 across the location pictures; placed on the
    // playfield page.
    const FieldSpec position = custom(authoring({"playfield", T::Text}));
    const int64_t byte = 255;
    const int64_t number = 65535;
    switch (kind) {
    case K::Game:
        // The machine: what every variant shares.
        return {
            important(text("title")),
            important(choice("ioBoards.platform", platforms())),
            integer("ioBoards.coinDoorClosedSwitch", 0, number),
            integer("ioBoards.gameOnSolenoid", 0, number),
            flag("ioBoards.boardFlippers"),
            text("ioBoards.serialPort"),
            // The RS485 bus's master and the playfield's size (model/BoardHardware.h): the
            // project's, on the pages that use them.
            authoring(on("wiring", choice("rs485.master", {"cpu", "usb"}, true))),
            shownWhen(authoring(on("wiring", choice("rs485.adapterResistors", {"none", "termination", "bias"}, true))),
                      "rs485.master", {"usb"}),
            // Where the master is, and its place there (on the playfield page, Boards).
            shownWhen(authoring(on("wiring", choice("rs485.masterMount", {"playfield", "cabinet", "backbox", "outside"}, true))),
                      "rs485.master", {"cpu", "usb"}),
            custom(authoring({"rs485.masterPlace", T::Text})),
            // The bus cable's corners as laid on the playfield page (model::busRoute()).
            custom(authoring({"rs485.route", T::Text})),
            // The machine's VPX table, a path (relative to the project folder where it lies in
            // it), never the file: VPX tables stay out of git. A variant's own takes its place.
            custom(authoring(text("vpxTable"))),
            // The machine's B2S backglass, a path too: every variant's without one of its own.
            custom(authoring(text("directb2s"))),
            // The machine's PUP and AltSound packs (folders) and ROM (a zip), paths as well
            // (project/AssetFields.h).
            custom(authoring(text("pupPack"))),
            custom(authoring(text("altsoundPack"))),
            custom(authoring(text("romFile"))),
            authoring(on("playfield", optionalInteger("playfieldSize.width", 200, 1500))),
            authoring(on("playfield", optionalInteger("playfieldSize.length", 400, 2500))),
            // The cabinet's bottom inside and the backbox's back wall, for the boards there.
            authoring(on("playfield", optionalInteger("cabinetSize.width", 300, 1200))),
            authoring(on("playfield", optionalInteger("cabinetSize.length", 500, 2500))),
            authoring(on("playfield", optionalInteger("backboxSize.width", 300, 1500))),
            authoring(on("playfield", optionalInteger("backboxSize.height", 300, 1500))),
            authoring(longText("notes")),
            // The machine's monitors, [{screen, name, width, height, pup}]: on the page
            // "monitors", for choosing a screen by name ([Translite] Screen, a variant's
            // [VirtualDMD] Screen); `pup` the PUP window a monitor shows (Backglass, ScoreView,
            // Topper), for converting PUP packs on the stick export (runtime/PupConvert.h).
            custom(authoring({"monitors", T::Text})),
            // The codec PUP packs are converted to on the stick export, by what the machine's
            // Raspberry Pi decodes in hardware: hevc (Pi 4 and 5, also without the field) or h264
            // (Pi 3 and Zero 2 W). A box on the page "monitors".
            custom(authoring(choice("pupCodec", {"hevc", "h264"}))),
            // The original manual, rule sheets, tips and strategies (model/Sources.h): on the
            // page "sources", never in the game folder.
            custom(authoring(on("sources", {"sources", T::Text}))),
        };
    case K::Variant: {
        // A game the machine runs: its engine, its ROM, game.yaml's blocks on their pages.
        fields = {
            important(text("title")),
            important(choice("ini.Game.Engine", {"pinmame", "script"})),
            important(text("ini.Game.Rom")),
            // The variant's own VPX table, a path, in place of the machine's (Trinity's).
            custom(authoring(text("vpxTable"))),
            // The variant's own B2S backglass, PUP and AltSound packs and ROM, paths in place of
            // the machine's, or false: none for this variant (project/AssetFields.h).
            custom(authoring(text("directb2s"))),
            custom(authoring(text("pupPack"))),
            custom(authoring(text("altsoundPack"))),
            custom(authoring(text("romFile"))),
            // ppuc takes it only without a ROM: with one, PinMAME reports the sound hardware.
            shownWhen(expert(text("ini.Game.AltSoundHardware")), "ini.Game.Engine", {"script"}),
            flag("gameYaml.kit"),
        };
        std::vector<FieldSpec> blocks = gameBlockFields();
        fields.insert(fields.end(), blocks.begin(), blocks.end());
        break;
    }
    case K::Board:
        fields = {
            important(text("description")),
            important(integer("number", 0, 255)),
            important(choice("type", {"IO_16_8_1", "IO_16x8_matrix", "Out_8x10", "Opto_16"}, true)),
            // Derived from the switches on the board when not set (runtime/RuntimePart.h).
            expert(choice("pollEvents", {"true", "false"}, true)),
            // How a polled board is polled: not written for a board nothing polls.
            shownUnless(expert(flag("slowSwitches")), "pollEvents", {"false"}),
            shownUnless(expert(flag("firstInChain")), "pollEvents", {"false"}),
            flag("virtual"),
            // Where it is built in and its place on the RS485 bus (model/BoardHardware.h):
            // the project's, for the playfield seen from below and the bus's jumpers. A virtual
            // board is not built.
            shownUnless(authoring(choice("mount", {"playfield", "cabinet", "backbox"}, true)), "virtual", {"true"}),
            shownUnless(authoring(optionalInteger("busPosition", 1, 16)), "virtual", {"true"}),
            custom(authoring({"underside", T::Text})),
        };
        break;
    case K::Switch:
        fields = {
            important(text("description")),
            important(integer("number", kLowestSwitchNumber, number)),
            important(reference("board", K::Board)),
            important(port(DeviceUse::Switch)),
            expert(integer("debounce", 0, byte)),
            expert(choice("debounceMode", {"standard", "fastFlip"})),
            flag("button"),
            cables,
            position,
        };
        break;
    case K::Output:
        fields = {
            important(text("description")),
            important(choice("type", {"coil", "flasher", "gi", "lamp", "motor", "shaker"})),
            important(integer("number", 0, number)),
            important(reference("board", K::Board)),
            important(port(DeviceUse::Output)),
            important(level("power")),
            integer("minPulseTime", 0, number),
            important(integer("maxPulseTime", 0, number)),
            level("holdPower"),
            integer("holdPowerActivationTime", 0, number),
            integer("coolDownTime", 0, 65535),
            reference("fastFlipSwitch", K::Switch, true),
            references("stopSwitches", K::Switch),
            flag("ballSearch"),
            expert(flag("dualWinding")),
            expert(flag("holdWinding")),
            expert(flag("ignoreGameOn")),
            expert(flag("romSpeed")),
            cables,
            position,
        };
        break;
    case K::PwmEffect:
        fields = {
            important(text("description")), text("name"),
            important(named(integer("effect", 0, byte), pwmEffectModes())),
            integer("duration", 0, number), integer("frequency", 0, number),
            level("minIntensity"), level("maxIntensity"),
            expert(integer("mode", 0, byte)), expert(integer("priority", 0, byte)),
            integer("repeat", -1, 32767),
            authoring(references("variants", K::Variant)),
        };
        triggerFields(fields);
        break;
    case K::LedString:
        fields = {
            important(text("description")),
            important(reference("board", K::Board)),
            important(port(DeviceUse::LedString)),
            important(choice("ledType", ledTypes())),
            level("brightness"),
            important(integer("amount", 0, 1024)),
            expert(integer("lightUp", 0, number)),
            expert(integer("afterGlow", 0, number)),
            {"segments", T::RangeList},
        };
        break;
    case K::Led:
        fields = {
            important(text("description")),
            // Without three lamps to mix (model/Lamps.h), one lamp and its color.
            shownWhen(important(integer("number", 0, number)), "red", {""}),
            important(fromOne(integer("ledNumber", 0, 1023))),
            authoring(choice("ledRole", {"lamp", "flasher", "gi", "segment"})),
            shownWhen({"color", T::Color}, "red", {""}),
            optionalInteger("red", 1, number),
            shownUnless(optionalInteger("green", 1, number), "red", {""}),
            shownUnless(optionalInteger("blue", 1, number), "red", {""}),
            shownUnless(flag("mixColors"), "red", {""}),
            expert(authoring(text("ledKind"))),
            shownWhen(expert(authoring(optionalInteger("variantNumber", 0, number))), "red",
                      {""}),
            shownWhen(expert(authoring(references("numberVariants", K::Variant))), "red", {""}),
            position,
        };
        break;
    case K::LedEffect:
        fields = {
            important(text("description")), text("name"),
            important(named(integer("effect", 0, byte), ledEffectModes())), {"colors", T::ColorList},
            integer("duration", 0, number), integer("speed", 0, number),
            integer("segment", 0, 9), integer("reverse", 0, 1), expert(flag("gamma")),
            expert(optionalInteger("fadeRate", 0, 7)), expert(optionalInteger("size", 0, 3)),
            expert(integer("mode", 0, byte)), expert(integer("priority", 0, byte)),
            integer("repeat", -1, 32767),
            authoring(references("variants", K::Variant)),
        };
        triggerFields(fields);
        break;
    case K::SwitchMatrix:
        fields = {
            text("description"), reference("board", K::Board), expert(boolean("activeLow")),
            integer("rows", 1, 16),
            // IO_16_8_1's scan, in microseconds (io-boards SwitchMatrixTiming.h): unset, the
            // board's 250 and 100.
            expert(optionalInteger("strobeTime", 20, 5000)),
            expert(optionalInteger("readDelay", 5, 3750)),
        };
        break;
    case K::MatrixSwitch:
        fields = {
            text("description"), integer("number", kLowestSwitchNumber, number), integer("port", 0, 255),
            flag("button"),
            // A switch matrix's row says nothing of an opto; a direct switch is one by its board.
            authoring(flag("opto")),
            cables,
            position,
        };
        break;
    case K::LampMatrix:
        fields = {text("description"), reference("board", K::Board), integer("rows", 1, 10),
                  authoring(choice("columns", {"hi1", "hi8"}, true))};
        break;
    case K::MatrixLamp:
        fields = {text("description"), integer("number", 0, number), integer("port", 0, 255),
                  position};
        break;
    case K::DipSwitch:
        fields = {text("description"), reference("variant", K::Variant), integer("number", 0, 255),
                  boolean("on")};
        break;
    case K::Slide:
        fields = {
            text("title"), integer("weight", 0, 9999), longText("text"),
            optionalInteger("durationMs", 1000, 600000), custom(text("image")),
            custom({"markers", T::Text}),
            authoring(references("variants", K::Variant)),
        };
        break;
    case K::Rule:
        fields = {
            text("title"), integer("weight", 0, 9999), choice("editorMode", {"lua", "blockly"}),
            authoring(choice("role", {"effect", "game"})),
            authoring(references("variants", K::Variant)),
        };
        break;
    }
    common(fields);
    return fields;
}

int64_t nextNumber(const Game& game, ComponentKind kind, int64_t first)
{
    int64_t highest = first - 1;
    for (const Component* component : game.ofKind(kind)) {
        highest = std::max(highest, intField(component->fields, "number", first - 1));
        for (const int64_t lamp : lampsOf(*component)) {
            highest = std::max(highest, lamp);
        }
    }
    return highest + 1;
}

// The board a new device goes on: its parent, or the board of its parent (a matrix's).
const Component* boardOf(const Game& game, const std::string& parentId)
{
    const Component* parent = game.find(parentId);
    // The machine stands for the PPUC/CPU, which has LED ports only (freePort()).
    if (parent && (parent->kind == K::Board || parent->kind == K::Game)) {
        return parent;
    }
    const Value* board = parent ? parent->fields.find("board") : nullptr;
    return board && board->isString() ? game.find(board->text()) : nullptr;
}

// The first pin of the use on the board that nothing uses yet.
std::optional<int64_t> freePort(const Game& game, const std::string& boardId, DeviceUse use)
{
    const Component* board = game.find(boardId);
    if (!board) {
        return std::nullopt;
    }
    // A new coil goes on an output connector first: an IO_16_8_1's inputs drive low power only.
    std::vector<int> candidates = usablePins(pinTypeName(*board), use);
    if (const BoardType* type = boardType(pinTypeName(*board));
        type && use == DeviceUse::Output) {
        std::stable_partition(candidates.begin(), candidates.end(), [&](int gpio) {
            return std::any_of(type->pins.begin(), type->pins.end(), [&](const BoardPin& pin) {
                return pin.gpio == gpio && pin.role == PinRole::Output;
            });
        });
    }
    for (const int gpio : candidates) {
        bool taken = false;
        for (const Component& component : game.components()) {
            const Value* parent = component.fields.find("board");
            if ((component.kind == K::Switch || component.kind == K::Output ||
                 component.kind == K::LedString) &&
                parent && parent->text() == boardId &&
                intField(component.fields, "port", -1) == gpio) {
                taken = true;
                break;
            }
        }
        if (!taken) {
            return gpio;
        }
    }
    return std::nullopt;
}

} // namespace

const std::vector<std::pair<int64_t, std::string_view>>& ledEffectModes()
{
    // WS2812FX's FX_MODE_* at the commit io-boards pins (libs/WS2812FX/src/modes_esp.h).
    // libppuc's name table has heartbeat at 64, multi_comet at 66, popcorn at 68 and oscillator
    // at 69, which are trifade, heartbeat, multi_comet and flipbook there: the numbers here are
    // the library's, and what the boards run.
    static const std::vector<std::pair<int64_t, std::string_view>> modes = {
        {0, "static"},          {1, "blink"},         {2, "breath"},
        {3, "color_wipe"},      {13, "scan"},         {18, "running_lights"},
        {22, "twinkle_fade_random"},                  {23, "sparkle"},
        {26, "strobe"},         {33, "chase_rainbow"}, {40, "running_color"},
        {42, "running_random"}, {43, "larson_scanner"}, {44, "comet"},
        {45, "fireworks"},      {48, "fire_flicker"}, {54, "tricolor_chase"},
        {55, "twinklefox"},     {56, "rain"},         {64, "trifade"},
        {66, "heartbeat"},      {68, "multi_comet"},  {69, "flipbook"},
        {70, "popcorn"},        {71, "oscillator"},
    };
    return modes;
}

const std::vector<std::pair<int64_t, std::string_view>>& pwmEffectModes()
{
    // io-boards' PWM_EFFECT_* (EventDispatcher/Event.h).
    static const std::vector<std::pair<int64_t, std::string_view>> modes = {
        {1, "sine"}, {2, "ramp_down_stop"}, {3, "impulse"}};
    return modes;
}

const std::vector<std::string_view>& gamePages()
{
    // ppuc.ini by task (model/IniPages.h), the playfield, the wiring and the files of the game
    // folder (media), and what the project knows about the original game (sources).
    static const std::vector<std::string_view> pages = {
        "display", "operation", "playfield", "wiring", "media", "sources"};
    return pages;
}

const std::vector<std::string_view>& variantPages()
{
    static const std::vector<std::string_view> pages = {
        "emGame", "tilt",  "ballSave", "switchGroups", "coilGiMappings", "packs",
        "display", "sound", "attract", "media", "playfield", "menu"};
    return pages;
}

std::vector<std::string_view> variantPages(std::string_view engine)
{
    // A custom game has the game without a ROM; the original ROM the coil-GI mappings, which
    // follow its coil numbers. What the game needs first, the experts' last.
    if (engine == "script") {
        return {"emGame", "packs", "display",  "scoreboard", "sound", "attract", "media",
                "playfield", "menu", "tilt", "ballSave", "switchGroups"};
    }
    return {"packs", "display", "sound", "attract", "media", "playfield", "menu", "tilt",
            "ballSave", "switchGroups", "coilGiMappings"};
}

Tier variantPageTier(std::string_view engine, std::string_view page)
{
    if (engine == "script") {
        // A custom game is its game flow; ball save and tilt are its to set, the switch groups
        // only for rules that ask for them.
        if (page == "emGame") {
            return Tier::Important;
        }
        return page == "switchGroups" ? Tier::Expert : Tier::Optional;
    }
    // An original ROM runs tilt, ball save and the rest itself: what ppuc adds to it is for an
    // expert.
    if (page == "tilt" || page == "ballSave" || page == "switchGroups" ||
        page == "coilGiMappings") {
        return Tier::Expert;
    }
    return Tier::Optional;
}

std::vector<std::string_view> shownVariantPages(std::string_view engine,
                                                const value::Value& fields, bool all)
{
    std::vector<std::string_view> shown;
    for (const std::string_view page : variantPages(engine)) {
        if (!all && variantPageTier(engine, page) == Tier::Expert) {
            // A page with something set stays, so that nothing in effect is out of sight.
            std::string_view path;
            if (page == "tilt") {
                path = "gameYaml.tilt";
            } else if (page == "ballSave") {
                path = "gameYaml.ballSave";
            } else if (page == "switchGroups") {
                path = "ioBoards.switchGroups";
            } else if (page == "coilGiMappings") {
                path = "ioBoards.coilGiMappings";
            }
            const value::Value* content = path.empty() ? nullptr : fieldAt(fields, path);
            if (!content || content->isEmpty()) {
                continue;
            }
        }
        shown.push_back(page);
    }
    return shown;
}

const std::vector<std::string_view>& platforms()
{
    static const std::vector<std::string_view> names = [] {
        std::vector<std::string_view> all;
        for (const Platform& platform : platformList()) {
            all.push_back(platform.name);
        }
        return all;
    }();
    return names;
}

const std::vector<std::string_view>& ledTypes()
{
    // In the order of io-boards' NeoPixel types (config-tool's field_ppuc_type).
    static const std::vector<std::string_view> names = {
        "RGB",  "RBG",  "GRB",  "GBR",  "BRG",  "BGR",  "RGBW", "RBGW", "GRBW", "GBRW",
        "BRGW", "BGRW", "WRGB", "WRBG", "WGRB", "WGBR", "WBRG", "WBGR", "RWGB", "RWBG",
        "GWRB", "GWBR", "BWRG", "BWGR", "RGWB", "RBWG", "GRWB", "GBWR", "BRWG", "BGWR"};
    return names;
}

const std::vector<FieldSpec>& fieldsOf(ComponentKind kind)
{
    static const std::vector<std::vector<FieldSpec>> table = [] {
        std::vector<std::vector<FieldSpec>> all;
        for (const KindInfo& info : kinds()) {
            if (static_cast<std::size_t>(info.kind) >= all.size()) {
                all.resize(static_cast<std::size_t>(info.kind) + 1);
            }
            all[static_cast<std::size_t>(info.kind)] = build(info.kind);
        }
        return all;
    }();
    return table[static_cast<std::size_t>(kind)];
}

const FieldSpec* fieldSpec(ComponentKind kind, std::string_view key)
{
    for (const FieldSpec& spec : fieldsOf(kind)) {
        if (spec.key == key) {
            return &spec;
        }
    }
    return nullptr;
}

bool fieldShown(const FieldSpec& spec, const Value& fields)
{
    if (spec.shownWhen.empty()) {
        return true;
    }
    const Value* other = fieldAt(fields, spec.shownWhen);
    std::string value = other && other->isScalar() ? other->text() : std::string();
    if (spec.shownWhen == mixedLampKeys().front() && value.empty() && mixesLamps(fields)) {
        // Any of an LED's three lamps counts for red, so that clearing red first hides neither
        // of the others with its number still in it.
        value = "?";
    }
    const bool listed = std::find(spec.shownValues.begin(), spec.shownValues.end(), value) !=
                        spec.shownValues.end();
    return spec.shownUnless ? !listed : listed;
}

bool showsOtherFields(ComponentKind kind, std::string_view key)
{
    const std::vector<FieldSpec>& fields = fieldsOf(kind);
    const std::vector<std::string_view>& lamps = mixedLampKeys();
    if (kind == K::Led && std::find(lamps.begin(), lamps.end(), key) != lamps.end()) {
        return true;
    }
    return std::any_of(fields.begin(), fields.end(),
                       [key](const FieldSpec& spec) { return spec.shownWhen == key; });
}

const Value* fieldAt(const Value& fields, std::string_view path)
{
    const Value* current = &fields;
    while (current) {
        const std::size_t dot = path.find('.');
        const std::string_view part = path.substr(0, dot);
        current = current->isMap() ? current->find(part) : nullptr;
        if (dot == std::string_view::npos) {
            return current;
        }
        path = path.substr(dot + 1);
    }
    return nullptr;
}

void setFieldAt(Value& fields, std::string_view path, std::optional<Value> value)
{
    Value* current = &fields;
    while (true) {
        const std::size_t dot = path.find('.');
        const std::string_view part = path.substr(0, dot);
        if (dot == std::string_view::npos) {
            if (value) {
                current->set(part, std::move(*value));
            } else {
                current->remove(part);
            }
            return;
        }
        Value* next = current->find(part);
        if (!next || !next->isMap()) {
            if (!value) {
                return;
            }
            next = &current->set(part, Value::map());
        }
        current = next;
        path = path.substr(dot + 1);
    }
}

bool isOnCpu(const Game& game, const Component& device)
{
    return device.kind == K::LedString && textField(device.fields, "board") == game.game().id;
}

std::string pinTypeName(const Component& board)
{
    return board.kind == K::Game ? std::string(kCpuTypeName) : textField(board.fields, "type");
}

Value newFields(const Game& game, ComponentKind kind, const std::string& parentId)
{
    Value fields = Value::map();
    const std::string_view parentKey = kindInfo(kind).parentKey;
    auto parent = [&] {
        if (!parentKey.empty()) {
            fields.set(parentKey, Value::string(parentId));
        }
    };
    const Component* board = boardOf(game, parentId);
    auto withPort = [&](DeviceUse use) {
        if (const std::optional<int64_t> gpio =
                board ? freePort(game, board->id, use) : std::nullopt) {
            fields.set("port", Value::integer(*gpio));
        }
    };
    switch (kind) {
    case K::Game:
        break;
    case K::Variant:
        // A new variant is a custom game; the original ROM's comes from an import.
        fields.set("ini", [] {
            Value ini = Value::map();
            Value section = Value::map();
            section.set("Engine", Value::string("script"));
            ini.set("Game", std::move(section));
            return ini;
        }());
        fields.set("gameYaml", Value::map());
        break;
    case K::Board:
        fields.set("description", Value::string("Board"));
        fields.set("number", Value::integer(nextNumber(game, kind, 1)));
        fields.set("type", Value::plain("IO_16_8_1"));
        break;
    case K::Switch:
        fields.set("description", Value::string("Switch"));
        fields.set("number", Value::integer(nextNumber(game, kind, 1)));
        parent();
        withPort(DeviceUse::Switch);
        fields.set("debounce", Value::integer(10));
        fields.set("debounceMode", Value::plain("standard"));
        break;
    case K::Output:
        // A coil as the wizard makes one: full power, and bounded (DeviceDefaults.php).
        fields.set("description", Value::string("Coil"));
        fields.set("type", Value::plain("coil"));
        fields.set("number", Value::integer(nextNumber(game, kind, 1)));
        parent();
        withPort(DeviceUse::Output);
        fields.set("power", Value::integer(255));
        fields.set("holdPower", Value::integer(0));
        fields.set("holdPowerActivationTime", Value::integer(0));
        fields.set("minPulseTime", Value::integer(0));
        fields.set("maxPulseTime", Value::integer(150));
        fields.set("fastFlipSwitch", Value::integer(0));
        fields.set("effects", Value());
        break;
    case K::PwmEffect:
        parent();
        fields.set("name", Value::string("effect"));
        fields.set("description", Value::string("Effect"));
        for (const char* key : {"duration", "effect", "frequency", "maxIntensity",
                                "minIntensity", "mode", "priority", "repeat"}) {
            fields.set(key, Value::integer(0));
        }
        fields.set("maxIntensity", Value::integer(255));
        break;
    case K::LedString:
        fields.set("description", Value::string("LED String"));
        parent();
        withPort(DeviceUse::LedString);
        fields.set("ledType", Value::plain("GRB"));
        fields.set("brightness", Value::integer(128));
        fields.set("amount", Value::integer(0));
        fields.set("lightUp", Value::integer(0));
        fields.set("afterGlow", Value::integer(0));
        fields.set("segments", Value::list());
        for (const char* list : {"lamps", "flashers", "gi", "effects"}) {
            fields.set(list, Value());
        }
        break;
    case K::Led: {
        parent();
        fields.set("ledRole", Value::string("lamp"));
        fields.set("description", Value::string("LED"));
        fields.set("number", Value::integer(nextNumber(game, kind, 1)));
        int64_t position = 0;
        for (const Component* led : game.childrenOf(parentId, K::Led)) {
            position = std::max(position, intField(led->fields, "ledNumber", -1) + 1);
        }
        fields.set("ledNumber", Value::integer(position));
        fields.set("color", Value::string("FFFFFF"));
        break;
    }
    case K::LedEffect:
        parent();
        fields.set("name", Value::string("effect"));
        fields.set("description", Value::string("LED Effect"));
        {
            Value colors = Value::list();
            colors.push(Value::string("FFFFFF"));
            fields.set("colors", std::move(colors));
        }
        for (const char* key :
             {"duration", "effect", "reverse", "segment", "speed", "mode", "priority", "repeat"}) {
            fields.set(key, Value::integer(0));
        }
        fields.set("speed", Value::integer(1000));
        break;
    case K::SwitchMatrix:
        fields.set("description", Value::string("Switch Matrix"));
        parent();
        fields.set("activeLow", Value::boolean(false));
        fields.set("rows", Value::integer(8));
        fields.set("switches", Value());
        break;
    case K::MatrixSwitch: {
        parent();
        fields.set("description", Value::string("Matrix Switch"));
        fields.set("number", Value::integer(nextNumber(game, K::MatrixSwitch, 11)));
        fields.set("board", Value());
        int64_t position = 0;
        for (const Component* sibling : game.childrenOf(parentId, K::MatrixSwitch)) {
            position = std::max(position, intField(sibling->fields, "port", -1) + 1);
        }
        fields.set("port", Value::integer(position));
        break;
    }
    case K::LampMatrix:
        fields.set("description", Value::string("Lamp Matrix"));
        parent();
        fields.set("rows", Value::integer(lampMatrixRows(lampMatrixPlatform(game)).value_or(8)));
        fields.set("columns",
                   Value::string(std::string(lampMatrixColumns(lampMatrixPlatform(game)))));
        fields.set("lamps", Value());
        break;
    case K::MatrixLamp: {
        parent();
        fields.set("description", Value::string("Lamp"));
        // The next lamp the machine's matrix has, where its number says; else the next number and
        // position there are.
        const std::string platform = lampMatrixPlatform(game);
        const bool fromOne = lampMatrixRows(platform) && platform != "WPC";
        const int64_t number = nextNumber(game, K::MatrixLamp, fromOne ? 1 : 11);
        fields.set("number", Value::integer(number));
        std::set<int64_t> taken;
        int64_t position = 0;
        for (const Component* sibling : game.childrenOf(parentId, K::MatrixLamp)) {
            taken.insert(intField(sibling->fields, "port", -1));
            position = std::max(position, intField(sibling->fields, "port", -1) + 1);
        }
        fields.set("port", Value::integer(position));
        // WPC has no lamps 19 and 20 between 18 and 21.
        Component lamp;
        lamp.kind = kind;
        for (int64_t candidate = number; candidate < number + 3; ++candidate) {
            lamp.fields = fields;
            lamp.fields.set("number", Value::integer(candidate));
            const std::optional<int64_t> place = lampMatrixPosition(game, lamp);
            if (place && !taken.count(*place)) {
                fields.set("number", Value::integer(candidate));
                fields.set("port", Value::integer(*place));
                break;
            }
        }
        break;
    }
    case K::DipSwitch:
        fields.set("description", Value::string("DIP Switch"));
        parent();
        fields.set("number", Value::integer(nextNumber(game, kind, 1)));
        fields.set("on", Value::boolean(false));
        break;
    case K::Rule: {
        fields.set("title", Value::string("New Rule"));
        fields.set("role", Value::string("effect"));
        int64_t weight = 0;
        for (const Component* rule : game.ofKind(K::Rule)) {
            weight = std::max(weight, intField(rule->fields, "weight") + 100);
        }
        fields.set("weight", Value::integer(weight));
        fields.set("enabled", Value::boolean(true));
        fields.set("editorMode", Value::string("lua"));
        break;
    }
    case K::Slide: {
        fields.set("title", Value::string("New Slide"));
        int64_t weight = 0;
        for (const Component* slide : game.ofKind(K::Slide)) {
            weight = std::max(weight, intField(slide->fields, "weight") + 100);
        }
        fields.set("weight", Value::integer(weight));
        break;
    }
    }
    return fields;
}

} // namespace ppucconfig::model
