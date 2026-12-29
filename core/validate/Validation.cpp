#include "validate/Validation.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <map>
#include <set>

#include "model/BoardHardware.h"
#include "model/BoardTypes.h"
#include "model/Coils.h"
#include "model/IniTiers.h"
#include "model/LampMatrix.h"
#include "model/Lamps.h"
#include "model/LuaApi.h"
#include "model/Platforms.h"
#include "model/Schema.h"
#include "project/KitAddons.h"
#include "runtime/RuntimePart.h"
#include "runtime/Scoreboard.h"
#include "runtime/Variants.h"
#include "validate/LuaCheck.h"

namespace ppucconfig::validate {

using model::Component;
using model::ComponentKind;
using model::Game;
using text::message;
using value::Value;

namespace {

class Checker {
public:
    explicit Checker(const Game& game)
        : m_game(game)
    {
    }

    std::vector<Issue> run()
    {
        checkBoards();
        checkDevices();
        checkSwitchNumbers();
        checkGameOnSolenoid();
        checkCoils();
        checkTimingSafeguards();
        checkRunTimeSettings();
        checkMatrices();
        checkLeds();
        checkLampCount();
        checkCpuLeds();
        checkRules();
        checkSlides();
        checkEffects();
        runtime::RuntimePart part = runtime::generateRuntimePart(m_game);
        for (text::Message& text : part.issueTexts) {
            add(Severity::Warning, {}, {}, std::move(text));
        }
        return std::move(m_issues);
    }

private:
    void add(Severity severity, const std::string& componentId, const std::string& field,
             text::Message text, int line = 0)
    {
        m_issues.push_back(
            {severity, componentId, field, text::render(text), line, std::move(text)});
    }

    void error(const Component& component, const std::string& field, text::Message text)
    {
        add(Severity::Error, component.id, field, std::move(text));
    }

    void warning(const Component& component, const std::string& field, text::Message text)
    {
        add(Severity::Warning, component.id, field, std::move(text));
    }

    std::vector<const Component*> active(ComponentKind kind) const
    {
        std::vector<const Component*> result;
        for (const Component* component : m_game.ofKind(kind)) {
            if (m_game.isActive(*component)) {
                result.push_back(component);
            }
        }
        return result;
    }

    const Component* referenced(const Component& component, const char* key) const
    {
        const Value* reference = component.fields.find(key);
        return reference && reference->isString() ? m_game.find(reference->text()) : nullptr;
    }

    static std::string numberText(const Component& component)
    {
        return std::to_string(model::intField(component.fields, "number"));
    }

    void checkBoards()
    {
        std::map<int64_t, const Component*> numbers;
        for (const Component* board : active(ComponentKind::Board)) {
            const int64_t number = model::intField(board->fields, "number", -1);
            if (!numbers.emplace(number, board).second) {
                error(*board, "number",
                      message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "board number %1 is used by another board"),
                              number));
            }
            const std::string type = model::textField(board->fields, "type");
            // A virtual board is the host's: it has no address switch to set.
            const Value* isVirtual = board->fields.find("virtual");
            const bool hardware = !(isVirtual && isVirtual->toBool().value_or(false));
            if (const text::Message refusal = model::addressRefusal(type, number);
                hardware && !refusal.empty()) {
                error(*board, "number", refusal);
            }
            if (hardware && model::boardRefusesPolling(*board) &&
                model::boardHasSwitches(m_game, *board)) {
                warning(*board, "pollEvents",
                        message(QT_TRANSLATE_NOOP(
                            "ppucconfig::core",
                            "board %1 has switches but is not polled for them (Polled for "
                            "switches: false): ppuc never reads them. Automatic polls a board "
                            "with switches."),
                                numberText(*board)));
            }
            if (!type.empty() && !model::boardType(type)) {
                warning(*board, "type",
                        message(QT_TRANSLATE_NOOP(
                                    "ppucconfig::core",
                                    "board type %1 is not one the tool knows; its pins are not "
                                    "checked"),
                                type));
            }
        }
    }

    // Devices on a board: the board is there, the port is one the device can use, and no two
    // devices share a port.
    void checkDevices()
    {
        std::map<std::pair<std::string, int64_t>, const Component*> ports;
        for (const ComponentKind kind :
             {ComponentKind::Switch, ComponentKind::Output, ComponentKind::LedString}) {
            for (const Component* device : active(kind)) {
                const Component* board = referenced(*device, "board");
                const bool onCpu = model::isOnCpu(m_game, *device);
                if (!onCpu && (!board || board->kind != ComponentKind::Board)) {
                    error(*device, "board",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core", "is on no board")));
                    continue;
                }
                const Value* portField = device->fields.find("port");
                const std::optional<int64_t> port =
                    portField ? portField->toInteger() : std::nullopt;
                if (!port) {
                    error(*device, "port",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core", "has no port")));
                    continue;
                }
                model::DeviceUse use = model::DeviceUse::Switch;
                if (kind == ComponentKind::LedString) {
                    use = model::DeviceUse::LedString;
                } else if (kind == ComponentKind::Output) {
                    // To its board an output of a GI string is a lamp too.
                    use = model::textField(device->fields, "type") == "lamp" ||
                                  model::isGiOutput(*device)
                              ? model::DeviceUse::Lamp
                              : model::DeviceUse::Output;
                }
                text::Message refusal = model::pinRefusal(model::pinTypeName(*board), use,
                                                          static_cast<int>(*port));
                if (!refusal.empty()) {
                    error(*device, "port", std::move(refusal));
                }
                const auto [it, inserted] = ports.emplace(std::pair{board->id, *port}, device);
                if (!inserted) {
                    error(
                        *device, "port",
                        message(QT_TRANSLATE_NOOP("ppucconfig::core", "shares its port with %1 %2"),
                                model::kindNoun(it->second->kind),
                                model::textField(it->second->fields, "description")));
                }
            }
        }
    }

    void checkSwitchNumbers()
    {
        std::map<int64_t, const Component*> numbers;
        for (const ComponentKind kind : {ComponentKind::Switch, ComponentKind::MatrixSwitch}) {
            for (const Component* device : active(kind)) {
                const int64_t number = model::intField(device->fields, "number", -1);
                // -3 and 243 are one switch (model/Platforms.h).
                const auto [it, inserted] = numbers.emplace(model::runtimeNumber(*device), device);
                if (!inserted) {
                    error(*device, "number",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "switch number %1 is used by %2 too"),
                                  number, model::textField(it->second->fields, "description")));
                }
            }
        }
    }

    // With a ROM, ppuc knows that a game runs from the platform's game-on solenoid; another number
    // never comes on, and with it the high power stays off. A game of its own rules names any.
    void checkGameOnSolenoid()
    {
        const Value& machine = m_game.game().fields;
        const Value* name = model::fieldAt(machine, "ioBoards.platform");
        const model::Platform* platform =
            model::platformOf(name && name->isScalar() ? name->text() : std::string());
        if (!platform || platform->gameOnSolenoids.empty() || !playsRom()) {
            return;
        }
        const Value* field = model::fieldAt(machine, "ioBoards.gameOnSolenoid");
        const int64_t number = field ? field->toInteger().value_or(0) : 0;
        const std::vector<int>& known = platform->gameOnSolenoids;
        if (std::find(known.begin(), known.end(), number) != known.end()) {
            return;
        }
        std::string expected;
        for (const int solenoid : known) {
            expected += (expected.empty() ? "" : ", ") + std::to_string(solenoid);
        }
        warning(m_game.game(), "ioBoards.gameOnSolenoid",
                message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                          "the game-on solenoid is %1; on %2 PinMAME turns on %3 "
                                          "while a game runs"),
                        number, platform->name, expected));
    }

    // Whether any of the machine's games plays a ROM.
    bool playsRom() const
    {
        const std::vector<const Component*> variants = runtime::variants(m_game);
        if (!variants.empty()) {
            return std::any_of(variants.begin(), variants.end(), [](const Component* variant) {
                return runtime::variantEngine(*variant) != "script" &&
                       !runtime::variantRom(*variant).empty();
            });
        }
        const Value* engine = model::fieldAt(m_game.game().fields, "ini.Game.Engine");
        const Value* rom = model::fieldAt(m_game.game().fields, "ini.Game.Rom");
        return rom && rom->isScalar() && !rom->text().empty() && rom->text() != "dummy" &&
               !(engine && engine->isScalar() && engine->text() != "pinmame");
    }

    // The board's timing safeguards beyond a coil's bound (checkCoils), and what it does
    // without them.
    //
    // A cool-down keeps a coil or motor off for a while after every activation (io-boards
    // 0.5.12). libppuc refuses it on anything else and on a flipper winding, which a player fires
    // again at once: the board would ignore the press. A sling's or a jet's cool-down is how soon
    // its switch may fire it again; without one the board falls back to 100 ms, and a kick without
    // a length to 30 ms. Those fallbacks hold, but nobody chose them, so they are warned about,
    // as libppuc does. So is a motor nothing bounds, and a flasher bulb without its own bound.
    void checkTimingSafeguards()
    {
        for (const Component* output : active(ComponentKind::Output)) {
            const Value& fields = output->fields;
            const std::string type = model::textField(fields, "type");
            if (model::isGiOutput(*output)) {
                const int64_t string = model::intField(fields, "number");
                if (string < 1 || string > model::kGiStrings) {
                    error(*output, "number",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "an output of the type gi has the number of "
                                                    "its GI string, 1 to %1"),
                                  model::kGiStrings));
                }
            }
            if (model::intField(fields, "coolDownTime") > 0) {
                if (type != "coil" && type != "motor") {
                    error(*output, "coolDownTime",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "only a coil or a motor has a cool-down")));
                } else if (model::holdsWhileSwitchClosed(fields)) {
                    error(*output, "coolDownTime",
                          message(QT_TRANSLATE_NOOP(
                              "ppucconfig::core",
                              "a flipper winding has no cool-down: a player presses again at "
                              "once, and the board would ignore the press")));
                }
            } else if (model::isKick(fields)) {
                warning(*output, "coolDownTime",
                        message(QT_TRANSLATE_NOOP(
                                    "ppucconfig::core",
                                    "no cool-down: how soon its switch may fire it again, as a "
                                    "kick rattles the leaf shut; the board waits %1 ms without "
                                    "one, the value to set unless the machine needs less"),
                                model::kProposedKickCoolDownMs));
            }
            if (model::isKick(fields) && model::intField(fields, "minPulseTime") == 0) {
                warning(*output, "minPulseTime",
                        message(QT_TRANSLATE_NOOP(
                            "ppucconfig::core",
                            "no kick length: the minimum pulse is how long the board kicks when "
                            "its switch closes; without one it kicks for 30 ms")));
            }
            // A flasher bulb on a PWM output: the board cuts it at its maximum pulse time, and
            // after 1000 ms without one (io-boards 0.5.12). A shaker is left out: the board's
            // effects drive it and no pulse limit applies (deferred).
            if (type == "flasher" && model::intField(fields, "maxPulseTime") < 1) {
                warning(*output, "maxPulseTime",
                        message(QT_TRANSLATE_NOOP(
                            "ppucconfig::core",
                            "no maximum pulse time: a flasher bulb left on cooks itself and its "
                            "socket, and the board cuts it after 1000 ms without one; set the "
                            "longest it may stay lit")));
            }
            if (type == "motor") {
                const bool holds = model::intField(fields, "holdPower") > 0 &&
                                   model::intField(fields, "holdPowerActivationTime") > 0;
                if (model::intField(fields, "maxPulseTime") < 1 && !holds) {
                    warning(*output, "maxPulseTime",
                            message(QT_TRANSLATE_NOOP(
                                "ppucconfig::core",
                                "nothing bounds this motor: with no maximum pulse time, a motor "
                                "left on by a hung game runs until the power goes; set the "
                                "longest it may run")));
                }
            }
        }
    }

    // A diagnostic for one run (Debug*, BenchTest, No*, SwitchMonitor) saved in the project
    // applies on every start of the machine: a bench test instead of the game, a log full of
    // debug lines. Kept, but warned about; the Play dialog sets them for one run.
    void checkRunTimeSettings()
    {
        const Value* ini = model::fieldAt(m_game.game().fields, runtime::kGameIni);
        if (!ini || !ini->isMap()) {
            return;
        }
        for (const Value::Member& section : ini->members()) {
            if (!section.second.isMap()) {
                continue;
            }
            for (const Value::Member& entry : section.second.members()) {
                if (model::iniTier(section.first, entry.first) != model::IniTier::RunTime ||
                    !entry.second.isScalar()) {
                    continue;
                }
                const std::string& text = entry.second.text();
                if (text.empty() || text == "false" || text == "0") {
                    continue;
                }
                warning(m_game.game(),
                        std::string(runtime::kGameIni) + "." + section.first + "." + entry.first,
                        message(QT_TRANSLATE_NOOP(
                                    "ppucconfig::core",
                                    "[%1] %2 is a setting for one run, a diagnostic: saved in "
                                    "the project it applies on every start of the machine; "
                                    "remove it and choose it in the Play dialog when needed"),
                                section.first, entry.first));
            }
        }
    }

    // Whether a hold winding is on the same button as the coil: the other half of its flipper.
    bool hasHoldWinding(const Component& coil)
    {
        const Value* button = coil.fields.find("fastFlipSwitch");
        for (const Component* other : active(ComponentKind::Output)) {
            const Value* winding = other->fields.find("holdWinding");
            const Value* otherButton = other->fields.find("fastFlipSwitch");
            if (other != &coil && winding && winding->toBool().value_or(false) && button &&
                otherButton && otherButton->text() == button->text()) {
                return true;
            }
        }
        return false;
    }

    // config-tool's CoilProtection: a coil something stops, and a flipper power winding with a
    // bound for when its end-of-stroke contact fails.
    void checkCoils()
    {
        for (const Component* output : active(ComponentKind::Output)) {
            const Value& fields = output->fields;
            if (model::textField(fields, "type") != "coil") {
                continue;
            }
            const auto flagSet = [&](const char* key) {
                const Value* field = fields.find(key);
                return field && field->toBool().value_or(false);
            };
            const Value* stops = fields.find("stopSwitches");
            const bool hasStops = stops && stops->isList() && !stops->items().empty();
            if (flagSet("holdWinding") && hasStops) {
                error(*output, "stopSwitches",
                      message(QT_TRANSLATE_NOOP(
                          "ppucconfig::core",
                          "a hold winding is not stopped by the end-of-stroke switch: it "
                          "is what keeps the finger up once the switch has closed; set "
                          "the stop switch on the power winding instead")));
                continue;
            }
            if (flagSet("dualWinding") && hasStops) {
                error(*output, "stopSwitches",
                      message(QT_TRANSLATE_NOOP(
                          "ppucconfig::core",
                          "a dual-wound coil hands over to its hold winding itself; "
                          "cutting its one output at the end-of-stroke switch would drop "
                          "the flipper")));
                continue;
            }
            if (flagSet("holdWinding") || flagSet("dualWinding")) {
                continue;
            }
            const int64_t maxPulse = model::intField(fields, "maxPulseTime");
            const Value* fastFlip = fields.find("fastFlipSwitch");
            const bool hasFastFlip =
                fastFlip && (fastFlip->isString() || fastFlip->toInteger().value_or(0) != 0);
            const bool holds = model::intField(fields, "holdPower") > 0 &&
                               model::intField(fields, "holdPowerActivationTime") > 0;
            // A flipper with a single winding (Stern SAM and later): its hold power keeps the
            // finger up. With a hold winding beside it, it is a power winding all the same.
            if (hasFastFlip && holds && !hasHoldWinding(*output)) {
                if (hasStops) {
                    warning(*output, "stopSwitches",
                            message(QT_TRANSLATE_NOOP(
                                "ppucconfig::core",
                                "this flipper holds with its hold power; a stop switch cuts its "
                                "only winding, and it drops with the button held: remove the "
                                "stop switch")));
                }
                if (maxPulse > 0 && maxPulse < kShortestFlipperHoldMs) {
                    warning(*output, "maxPulseTime",
                            message(QT_TRANSLATE_NOOP(
                                        "ppucconfig::core",
                                        "this flipper holds with its hold power, but drops after "
                                        "%1 ms with the button held: set the maximum pulse time "
                                        "to 0"),
                                    maxPulse));
                }
                continue;
            }
            if (hasFastFlip && hasStops) {
                if (maxPulse < 1 || maxPulse > kFlipperPowerMaxPulseMs) {
                    error(*output, "maxPulseTime",
                          message(QT_TRANSLATE_NOOP(
                                      "ppucconfig::core",
                                      "a flipper power winding needs a maximum pulse time of 1 "
                                      "to %1 ms for when its end-of-stroke contact fails; WPC "
                                      "used 30 to 40"),
                                  kFlipperPowerMaxPulseMs));
                }
                continue;
            }
            if (maxPulse < 1 && !holds) {
                error(*output, "maxPulseTime",
                      message(QT_TRANSLATE_NOOP(
                          "ppucconfig::core",
                          "nothing bounds this coil: with no maximum pulse time and no "
                          "hold power a coil left on burns; set one, or mark it as a hold "
                          "winding or dual-wound")));
            }
        }
        // A switch on another board reaches this one over the bus (io-boards' EventDispatcher
        // merges the other boards' switch frames), a bus cycle later than its own. With the boards
        // driving the flippers, libppuc refuses that outright (ValidateBoardFlippers()).
        const Value* boardFlippers =
            model::fieldAt(m_game.game().fields, std::string(runtime::kGameIoBoards) + ".boardFlippers");
        const bool flippersOnBoards = boardFlippers && boardFlippers->toBool().value_or(false);
        for (const Component* output : active(ComponentKind::Output)) {
            const Component* board = referenced(*output, "board");
            auto sameBoard = [&](const Value& reference, const char* field) {
                const Component* device =
                    reference.isString() ? m_game.find(reference.text()) : nullptr;
                if (!device || !board || device->kind != ComponentKind::Switch ||
                    referenced(*device, "board") == board) {
                    return;
                }
                if (flippersOnBoards) {
                    error(*output, field,
                          message(QT_TRANSLATE_NOOP(
                                      "ppucconfig::core",
                                      "switch %1 is on another board; with the boards driving "
                                      "the flippers, ppuc refuses a flipper whose button or "
                                      "end-of-stroke switch is not on its own board"),
                                  numberText(*device)));
                } else {
                    warning(*output, field,
                            message(QT_TRANSLATE_NOOP(
                                        "ppucconfig::core",
                                        "switch %1 is on another board: it reaches this one over "
                                        "the bus, a bus cycle later than a switch of its own"),
                                    numberText(*device)));
                }
            };
            if (const Value* fastFlip = output->fields.find("fastFlipSwitch")) {
                sameBoard(*fastFlip, "fastFlipSwitch");
            }
            if (const Value* stops = output->fields.find("stopSwitches"); stops && stops->isList()) {
                for (const Value& stop : stops->items()) {
                    sameBoard(stop, "stopSwitches");
                }
            }
        }
    }

    void checkMatrices()
    {
        for (const bool lamp : {false, true}) {
            const ComponentKind matrixKind =
                lamp ? ComponentKind::LampMatrix : ComponentKind::SwitchMatrix;
            const ComponentKind childKind =
                lamp ? ComponentKind::MatrixLamp : ComponentKind::MatrixSwitch;
            const std::vector<const Component*> matrices = active(matrixKind);
            if (matrices.size() > 1) {
                error(*matrices[1], {},
                      message(lamp ? QT_TRANSLATE_NOOP(
                                         "ppucconfig::core",
                                         "a game has one lamp matrix; only the first is written")
                                   : QT_TRANSLATE_NOOP(
                                         "ppucconfig::core",
                                         "a game has one switch matrix; only the first is "
                                         "written")));
            }
            for (const Component* matrix : matrices) {
                const Component* board = referenced(*matrix, "board");
                if (!board) {
                    error(*matrix, "board",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core", "is on no board")));
                    continue;
                }
                const std::string type = model::textField(board->fields, "type");
                const int rows = static_cast<int>(model::intField(matrix->fields, "rows"));
                text::Message refusal = model::matrixRefusal(type, lamp, rows);
                if (!refusal.empty()) {
                    error(*matrix, "rows", std::move(refusal));
                    continue;
                }
                if (!lamp) {
                    checkMatrixTiming(*matrix, type);
                }
                if (const int count = lamp ? model::misplacedLamps(m_game, *matrix) : 0) {
                    warning(*matrix, {},
                            message(QT_TRANSLATE_NOOP(
                                        "ppucconfig::core",
                                        "lamps not at the position their number has in the lamp "
                                        "matrix of %2: %1"),
                                    count, model::lampMatrixPlatform(m_game)));
                }
                const int positions = model::matrixPositions(type, lamp, rows);
                std::map<int64_t, const Component*> taken;
                for (const Component* child : m_game.childrenOf(matrix->id, childKind)) {
                    if (!model::isEnabled(child->fields)) {
                        continue;
                    }
                    const int64_t position = model::intField(child->fields, "port", -1);
                    if (positions > 0 && (position < 0 || position >= positions)) {
                        error(*child, "port",
                              message(QT_TRANSLATE_NOOP(
                                          "ppucconfig::core",
                                          "position %1 is outside the matrix: with %2 rows on %3 "
                                          "the positions are 0 to %4"),
                                      position, rows, type.empty() ? "IO_16_8_1" : type,
                                      positions - 1));
                    }
                    if (!taken.emplace(position, child).second) {
                        error(*child, "port",
                              message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                        "position %1 is taken by %2"),
                                      position,
                                      model::textField(taken[position]->fields, "description")));
                    }
                }
            }
        }
    }

    // IO_16_8_1's strobe and read delay (io-boards SwitchMatrixTiming.h): the read by three
    // quarters of the strobe at the latest; IO_16x8_matrix scans at its own clock.
    void checkMatrixTiming(const Component& matrix, const std::string& type)
    {
        const Value* strobe = matrix.fields.find("strobeTime");
        const Value* read = matrix.fields.find("readDelay");
        const bool strobeSet = strobe && strobe->toInteger().has_value();
        const bool readSet = read && read->toInteger().has_value();
        if (!strobeSet && !readSet) {
            return;
        }
        if (type == "IO_16x8_matrix") {
            error(matrix, strobeSet ? "strobeTime" : "readDelay",
                  message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                            "IO_16x8_matrix scans its matrix at its own clock: the "
                                            "strobe time and the read delay are for IO_16_8_1")));
            return;
        }
        const int64_t strobeUs = strobeSet ? *strobe->toInteger() : 250;
        if (readSet && *read->toInteger() * 4 > strobeUs * 3) {
            error(matrix, "readDelay",
                  message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                            "the rows are read by three quarters of the %1 us "
                                            "strobe at the latest, %2 us"),
                          strobeUs, strobeUs * 3 / 4));
        }
    }

    void checkLeds()
    {
        for (const Component* string : active(ComponentKind::LedString)) {
            const int64_t amount = model::intField(string->fields, "amount");
            std::map<int64_t, const Component*> positions;
            for (const Component* led : m_game.childrenOf(string->id, ComponentKind::Led)) {
                if (!model::isEnabled(led->fields)) {
                    continue;
                }
                const int64_t position = model::intField(led->fields, "ledNumber", -1);
                if (position < 0 || position >= amount) {
                    warning(*led, "ledNumber",
                            message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                      "position %1 is beyond the %2 LEDs of %3"),
                                    position + 1, amount,
                                    model::textField(string->fields, "description")));
                }
                checkMixedLamps(*led);
                // A variant number needs its variants, and they need the number.
                const Value* named = led->fields.find("numberVariants");
                const bool hasVariants = named && named->isList() && !named->items().empty();
                const Value* own = led->fields.find("variantNumber");
                const bool hasNumber = own && own->isScalar() && !own->text().empty();
                if (hasVariants != hasNumber) {
                    warning(*led, hasNumber ? "numberVariants" : "variantNumber",
                            message(hasNumber
                                        ? QT_TRANSLATE_NOOP("ppucconfig::core",
                                                            "the variant number is in no variant")
                                        : QT_TRANSLATE_NOOP("ppucconfig::core",
                                                            "variants are named for the variant "
                                                            "number, but it has none")));
                }
                const auto [it, inserted] = positions.emplace(position, led);
                if (!inserted && model::textField(led->fields, "ledRole") != "segment" &&
                    model::textField(it->second->fields, "ledRole") != "segment") {
                    error(*led, "ledNumber",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "position %1 of the string is taken by %2"),
                                  position + 1, model::textField(it->second->fields, "description")));
                }
            }
        }
    }

    // An LED that mixes three lamps (model/Lamps.h): all three, each a lamp, and only in the role
    // of a lamp, as libppuc takes it.
    void checkMixedLamps(const Component& led)
    {
        if (!model::mixesLamps(led.fields)) {
            return;
        }
        const std::string role = model::textField(led.fields, "ledRole");
        if (!role.empty() && role != "lamp") {
            error(led, "red",
                  message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                            "only an LED in the role lamp mixes three lamps: "
                                            "clear red, green and blue, or change the role")));
            return;
        }
        for (const std::string_view key : model::mixedLampKeys()) {
            const Value* field = led.fields.find(key);
            const std::optional<int64_t> number = field ? field->toInteger() : std::nullopt;
            if (!number || *number < 1 || *number > 65535) {
                error(led, std::string(key),
                      message(QT_TRANSLATE_NOOP(
                          "ppucconfig::core",
                          "an LED that mixes three lamps needs a lamp number from 1 for red, "
                          "green and blue; clear all three for an LED with one lamp")));
                return;
            }
        }
    }

    // The output frame has room for so many lamps, whatever their numbers; libppuc refuses more.
    void checkLampCount()
    {
        // The lamps that start an effect on a board: one of an insert that mixes its color has to
        // be on the bus as well.
        std::set<int64_t> triggers;
        for (const ComponentKind kind : {ComponentKind::PwmEffect, ComponentKind::LedEffect}) {
            for (const Component* effect : active(kind)) {
                const Component* string =
                    m_game.find(model::textField(effect->fields, "string"));
                if (string && model::isOnCpu(m_game, *string)) {
                    continue;
                }
                const Value* trigger = effect->fields.find("simpleTrigger");
                if (trigger && trigger->isMap() &&
                    model::textField(*trigger, "source") == "lamp") {
                    triggers.insert(model::intField(*trigger, "number"));
                }
            }
        }
        std::set<int64_t> lamps;
        std::set<std::vector<int64_t>> inserts;
        for (const ComponentKind kind :
             {ComponentKind::Led, ComponentKind::MatrixLamp, ComponentKind::Output}) {
            for (const Component* component : active(kind)) {
                const std::vector<int64_t> own = model::lampsOf(*component);
                if (kind == ComponentKind::Led && model::mixesColors(component->fields)) {
                    inserts.insert(own);
                    std::copy_if(own.begin(), own.end(), std::inserter(lamps, lamps.end()),
                                 [&](int64_t lamp) { return triggers.count(lamp) != 0; });
                    continue;
                }
                lamps.insert(own.begin(), own.end());
            }
        }
        const std::size_t count = lamps.size() + inserts.size();
        if (count > model::kMaxLamps) {
            error(m_game.game(), {},
                  message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                            "the game uses %1 lamp numbers; the boards take %2 at "
                                            "most"),
                          count, model::kMaxLamps));
        }
    }

    // The LED strings on the PPUC/CPU: what libppuc refuses there (ValidateCpuLedStripes()), and
    // strings left there after the master became a USB adapter.
    void checkCpuLeds()
    {
        for (const Component* string : active(ComponentKind::LedString)) {
            if (!model::isOnCpu(m_game, *string)) {
                continue;
            }
            const model::BusMaster master = model::busMaster(m_game);
            if (master == model::BusMaster::Usb) {
                error(*string, "board",
                      message(QT_TRANSLATE_NOOP(
                          "ppucconfig::core",
                          "is on the PPUC/CPU, but the bus master is a USB-RS485 adapter, which "
                          "has no LED ports: put it on an I/O board, or change the RS485 bus "
                          "master on the Wiring page")));
            } else if (master == model::BusMaster::Unknown) {
                warning(*string, "board",
                        message(QT_TRANSLATE_NOOP(
                            "ppucconfig::core",
                            "is on the PPUC/CPU, but the machine does not say it has one: set the "
                            "RS485 bus master on the Wiring page")));
            }
            if (model::intField(string->fields, "amount") < 1) {
                error(*string, "amount",
                      message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "the number of LEDs is not set")));
            }
            const Value* segments = string->fields.find("segments");
            if (segments && segments->isList() &&
                segments->items().size() > model::kMaxCpuLedSegments) {
                error(*string, "segments",
                      message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "a string on the PPUC/CPU has at most %1 segments, "
                                                "this one has %2"),
                              model::kMaxCpuLedSegments, segments->items().size()));
            }
            for (const Component* led : m_game.childrenOf(string->id, ComponentKind::Led)) {
                if (model::isEnabled(led->fields) &&
                    model::textField(led->fields, "ledRole") != "segment") {
                    error(*led, "ledRole",
                          message(QT_TRANSLATE_NOOP(
                              "ppucconfig::core",
                              "the PPUC/CPU only plays effects, no single lamps, flashers or GI: "
                              "put the LED on an I/O board, or make a segment of one LED with an "
                              "effect the lamp triggers")));
                }
            }
        }
    }

    // What libppuc refuses in an effect, and segments that do not fit their string.
    void checkEffects()
    {
        for (const ComponentKind kind : {ComponentKind::PwmEffect, ComponentKind::LedEffect}) {
            for (const Component* effect : active(kind)) {
                const Value* trigger = effect->fields.find("simpleTrigger");
                if (trigger && trigger->isMap()) {
                    const bool source = !model::textField(*trigger, "source").empty();
                    const bool number = trigger->find("number") != nullptr;
                    const bool value = trigger->find("value") != nullptr;
                    if (!(source && number && value)) {
                        error(*effect, "simpleTrigger.source",
                              message(QT_TRANSLATE_NOOP(
                                  "ppucconfig::core",
                                  "the trigger needs what triggers it, its number and its "
                                  "value; clear all three for an effect only rules "
                                  "start")));
                    }
                }
            }
        }
        for (const Component* string : active(ComponentKind::LedString)) {
            const int64_t amount = model::intField(string->fields, "amount");
            const Value* segments = string->fields.find("segments");
            const std::size_t count =
                segments && segments->isList() ? segments->items().size() : 0;
            std::set<int64_t> numbers;
            for (std::size_t i = 0; i < count; ++i) {
                const Value& range = segments->items()[i];
                const int64_t segmentNumber = model::intField(range, "number", -1);
                const int64_t from = model::intField(range, "from");
                const int64_t to = model::intField(range, "to");
                if (from > to || from < 0 || to >= amount) {
                    error(*string, "segments",
                          message(QT_TRANSLATE_NOOP(
                                      "ppucconfig::core",
                                      "segment %1 (%2-%3) is not within the %4 LEDs of the "
                                      "string"),
                                  segmentNumber, from + 1, to + 1, amount));
                }
                if (!numbers.insert(segmentNumber).second) {
                    error(*string, "segments",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "segment number %1 is used twice"),
                                  segmentNumber));
                }
            }
            for (const Component* effect : m_game.childrenOf(string->id, ComponentKind::LedEffect)) {
                if (!model::isEnabled(effect->fields)) {
                    continue;
                }
                const Value* colors = effect->fields.find("colors");
                const std::size_t colorCount =
                    colors && colors->isList() ? colors->items().size() : 0;
                if (colorCount == 0 || colorCount > 3) {
                    error(*effect, "colors",
                          message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "an LED effect needs one to three colors")));
                }
                // An effect names its segment by the segment's number (the firmware's
                // setSegment()); 0 without segments is the whole string.
                const int64_t segment = model::intField(effect->fields, "segment");
                if ((count > 0 || segment != 0) && !numbers.count(segment)) {
                    // libppuc refuses it on the PPUC/CPU; a board ignores the effect.
                    add(model::isOnCpu(m_game, *string) ? Severity::Error : Severity::Warning,
                        effect->id, "segment",
                        message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                  "segment %1 is not a segment of the string %2"),
                                segment, model::textField(string->fields, "description")));
                }
            }
        }
    }

    // What ppuc would skip or fail to show.
    void checkSlides()
    {
        std::set<std::string> assets;
        for (const model::Asset& asset : m_game.assets()) {
            assets.insert(asset.path);
        }
        for (const Component* slide : active(ComponentKind::Slide)) {
            const std::string image = model::textField(slide->fields, "image");
            const std::string text = model::textField(slide->fields, "text");
            if (image.empty() && text.empty()) {
                warning(
                    *slide, "text",
                    message(QT_TRANSLATE_NOOP(
                        "ppucconfig::core", "neither a picture nor words: the slide is left out")));
            }
            if (!image.empty() &&
                !assets.count(std::string(runtime::kSlidesFolder) + "/" + image)) {
                warning(*slide, "image",
                        message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                  "the picture %1 is not in the game"),
                                image));
            }
            const Value* markers = slide->fields.find("markers");
            if (markers && markers->isList() && !markers->items().empty() && image.empty()) {
                warning(*slide, "markers",
                        message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                  "markers without a picture are not shown")));
            }
        }
    }

    std::set<int64_t> numbersOf(std::initializer_list<ComponentKind> kinds) const
    {
        std::set<int64_t> numbers;
        for (const ComponentKind kind : kinds) {
            for (const Component* component : active(kind)) {
                numbers.insert(model::runtimeNumber(*component));
            }
        }
        return numbers;
    }

    // A rule's Lua: that it compiles, that the ppuc functions it calls exist and that the switch,
    // coil and lamp numbers it writes as literals are the game's. Rules that ppuc does not load
    // (disabled, empty) are not judged.
    void checkRules()
    {
        struct Source {
            const Component* rule;
            const std::string* lua;
        };
        std::vector<Source> sources;
        for (const Component* rule : active(ComponentKind::Rule)) {
            const auto lua = rule->attachments.find("lua");
            if (lua != rule->attachments.end() && !lua->second.empty()) {
                sources.push_back({rule, &lua->second});
            }
        }
        if (sources.empty()) {
            return;
        }

        // All rules share one Lua state in ppuc, so a helper one rule puts on the ppuc table
        // is the others' to call.
        std::map<const Component*, std::vector<LuaApiUse>> uses;
        std::set<std::string> defined;
        for (const Source& source : sources) {
            uses[source.rule] = luaApiUses(*source.lua);
            for (const LuaApiUse& use : uses[source.rule]) {
                if (use.defined) {
                    defined.insert(use.name);
                }
            }
        }

        const std::set<int64_t> switches =
            numbersOf({ComponentKind::Switch, ComponentKind::MatrixSwitch});
        std::set<int64_t> coils;
        std::set<int64_t> lamps = numbersOf({ComponentKind::MatrixLamp, ComponentKind::Led});
        for (const Component* led : active(ComponentKind::Led)) {
            const std::vector<int64_t> own = model::lampsOf(*led);
            lamps.insert(own.begin(), own.end());
        }
        for (const Component* output : active(ComponentKind::Output)) {
            if (model::isGiOutput(*output)) {
                continue;
            }
            const int64_t number = model::intField(output->fields, "number", -1);
            (model::textField(output->fields, "type") == "lamp" ? lamps : coils).insert(number);
        }

        for (const Source& source : sources) {
            const Component& rule = *source.rule;
            if (const auto syntax = luaSyntaxError(*source.lua)) {
                add(Severity::Error, rule.id, "lua",
                    onLine(syntax->line, text::literal(syntax->message)), syntax->line);
            }
            for (const LuaApiUse& use : uses[&rule]) {
                checkUse(rule, use, defined, switches, coils, lamps);
            }
        }
    }

    // The message with the line it is about in front, when it is about one.
    static text::Message onLine(int line, text::Message text)
    {
        return line > 0
            ? message(QT_TRANSLATE_NOOP("ppucconfig::core", "line %1: %2"), line, std::move(text))
            : text;
    }

    void luaWarning(const Component& rule, int line, text::Message text)
    {
        add(Severity::Warning, rule.id, "lua", onLine(line, std::move(text)), line);
    }

    void checkUse(const Component& rule, const LuaApiUse& use, const std::set<std::string>& defined,
                  const std::set<int64_t>& switches, const std::set<int64_t>& coils,
                  const std::set<int64_t>& lamps)
    {
        if (model::isLuaApiTable(use.name)) {
            return;
        }
        if (use.defined) {
            // A handler with a typo is never called, and nothing says so at the machine.
            const std::string member = use.name.substr(use.name.rfind('.') + 1);
            const auto startsWord = [&member](const std::string& prefix) {
                return member.size() > prefix.size() && member.rfind(prefix, 0) == 0 &&
                       std::isupper(static_cast<unsigned char>(member[prefix.size()])) != 0;
            };
            const bool looksLikeHandler = startsWord("on") || startsWord("can");
            if (looksLikeHandler && !model::findLuaHandler(use.name) &&
                !model::findLuaFunction(use.name)) {
                luaWarning(rule, use.line,
                           message(QT_TRANSLATE_NOOP("ppucconfig::core", "ppuc never calls %1"),
                                   use.name));
            }
            return;
        }
        const model::LuaFunction* function = model::findLuaFunction(use.name);
        if (!function) {
            if (use.called && !model::findLuaHandler(use.name) && !defined.count(use.name)) {
                luaWarning(rule, use.line,
                           message(QT_TRANSLATE_NOOP("ppucconfig::core", "ppuc has no function %1"),
                                   use.name));
            }
            return;
        }
        if (!use.firstInteger) {
            return;
        }
        const int64_t number = *use.firstInteger;
        const auto missing = [&](const std::set<int64_t>& numbers, const char* pattern) {
            if (!numbers.count(number)) {
                luaWarning(rule, use.line, message(pattern, use.name, number));
            }
        };
        switch (function->first) {
        case model::LuaArgument::Switch:
            missing(switches,
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1(%2): the game has no switch %2"));
            break;
        case model::LuaArgument::Coil:
            missing(coils,
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1(%2): the game has no coil %2"));
            break;
        case model::LuaArgument::Lamp:
            missing(lamps,
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1(%2): the game has no lamp %2"));
            break;
        case model::LuaArgument::None:
            break;
        }
    }

    const Game& m_game;
    std::vector<Issue> m_issues;
};

} // namespace

std::vector<Issue> validate(const Game& game)
{
    const std::vector<const Component*> all = runtime::variants(game);
    if (all.empty()) {
        return Checker(game).run();
    }
    // Every enabled variant's game, as it would run (runtime/Variants.h). What is about the
    // variant's settings is the variant's issue; what the machine has wrong is found once.
    std::vector<Issue> issues;
    auto known = [&](const Issue& issue) {
        return std::any_of(issues.begin(), issues.end(), [&](const Issue& other) {
            return other.severity == issue.severity && other.componentId == issue.componentId &&
                   other.field == issue.field && other.message == issue.message &&
                   other.line == issue.line;
        });
    };
    for (const Component* variant : all) {
        if (!game.isActive(*variant)) {
            continue;
        }
        for (Issue& issue : Checker(runtime::resolveVariant(game, variant->id)).run()) {
            if (issue.componentId.empty() || issue.componentId == game.game().id) {
                const bool variantField =
                    issue.field.rfind(runtime::kGameGameYaml, 0) == 0 ||
                    issue.field.rfind("ini.Game", 0) == 0 ||
                    std::any_of(runtime::variantIoBoardsKeys().begin(),
                                runtime::variantIoBoardsKeys().end(), [&](const std::string& key) {
                                    return issue.field.rfind(
                                               std::string(runtime::kGameIoBoards) + "." + key,
                                               0) == 0;
                                });
                if (variantField) {
                    issue.componentId = variant->id;
                }
            }
            if (!known(issue)) {
                issues.push_back(std::move(issue));
            }
        }
        // The kit add-ons it names: the project has to hold them, to copy them into its game
        // folder (ppuc loads them only from there).
        for (const std::string& name : project::variantKitAddons(*variant)) {
            if (!project::projectKitAddon(game, name)) {
                text::Message text = text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "The variant names the kit add-on %1, which the project does "
                                      "not have (its page, Kit add-ons)"),
                    name);
                issues.push_back({Severity::Error, variant->id, "gameYaml.kitAddons",
                                  text::render(text), 0, std::move(text)});
            }
        }
        // A custom game's scoreboard: its layout read, and every file it names there.
        if (runtime::variantEngine(*variant) == "script") {
            const runtime::ScoreboardFacts scoreboard =
                runtime::scoreboardFacts(game, variant->id);
            const auto add = [&](text::Message text) {
                issues.push_back({Severity::Error, variant->id, "scoreboard", text::render(text),
                                  0, std::move(text)});
            };
            if (!scoreboard.error.empty()) {
                add(text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "The scoreboard cannot be read: %1"),
                                  scoreboard.error));
            }
            for (const std::string& file : scoreboard.missing) {
                add(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "The scoreboard names %1, which is not among the game's "
                                      "files (scoreboard/)"),
                    file));
            }
        }
    }
    return issues;
}

} // namespace ppucconfig::validate
