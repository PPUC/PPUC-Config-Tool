#include "validate/Validation.h"

#include <cctype>
#include <map>
#include <set>

#include "model/BoardTypes.h"
#include "model/LuaApi.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"
#include "validate/LuaCheck.h"

namespace ppucconfig::validate {

using model::Component;
using model::ComponentKind;
using model::Game;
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
        checkCoils();
        checkMatrices();
        checkLeds();
        checkRules();
        checkSlides();
        checkEffects();
        runtime::RuntimePart part = runtime::generateRuntimePart(m_game);
        for (const std::string& message : part.issues) {
            m_issues.push_back({Severity::Warning, {}, {}, message});
        }
        return std::move(m_issues);
    }

private:
    void error(const Component& component, const std::string& field, const std::string& message)
    {
        m_issues.push_back({Severity::Error, component.id, field, message});
    }

    void warning(const Component& component, const std::string& field,
                 const std::string& message)
    {
        m_issues.push_back({Severity::Warning, component.id, field, message});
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
                      "board number " + std::to_string(number) + " is used by another board");
            }
            const std::string type = model::textField(board->fields, "type");
            if (!type.empty() && !model::boardType(type)) {
                warning(*board, "type",
                        "board type " + type + " is not one the tool knows; its pins are not "
                                               "checked");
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
                if (!board || board->kind != ComponentKind::Board) {
                    error(*device, "board", "is on no board");
                    continue;
                }
                const Value* portField = device->fields.find("port");
                const std::optional<int64_t> port =
                    portField ? portField->toInteger() : std::nullopt;
                if (!port) {
                    error(*device, "port", "has no port");
                    continue;
                }
                model::DeviceUse use = model::DeviceUse::Switch;
                if (kind == ComponentKind::LedString) {
                    use = model::DeviceUse::LedString;
                } else if (kind == ComponentKind::Output) {
                    use = model::textField(device->fields, "type") == "lamp"
                              ? model::DeviceUse::Lamp
                              : model::DeviceUse::Output;
                }
                const std::string refusal = model::pinRefusal(
                    model::textField(board->fields, "type"), use, static_cast<int>(*port));
                if (!refusal.empty()) {
                    error(*device, "port", refusal);
                }
                const auto [it, inserted] = ports.emplace(std::pair{board->id, *port}, device);
                if (!inserted) {
                    error(*device, "port",
                          "shares its port with " + std::string(model::kindName(it->second->kind)) +
                              " " + model::textField(it->second->fields, "description"));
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
                const auto [it, inserted] = numbers.emplace(number, device);
                if (!inserted) {
                    error(*device, "number",
                          "switch number " + std::to_string(number) + " is used by " +
                              model::textField(it->second->fields, "description") + " too");
                }
            }
        }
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
                      "a hold winding is not stopped by the end-of-stroke switch: it is what "
                      "keeps the finger up once the switch has closed; set the stop switch on "
                      "the power winding instead");
                continue;
            }
            if (flagSet("dualWinding") && hasStops) {
                error(*output, "stopSwitches",
                      "a dual-wound coil hands over to its hold winding itself; cutting its "
                      "one output at the end-of-stroke switch would drop the flipper");
                continue;
            }
            if (flagSet("holdWinding") || flagSet("dualWinding")) {
                continue;
            }
            const int64_t maxPulse = model::intField(fields, "maxPulseTime");
            const Value* fastFlip = fields.find("fastFlipSwitch");
            const bool hasFastFlip =
                fastFlip && (fastFlip->isString() || fastFlip->toInteger().value_or(0) != 0);
            if (hasFastFlip && hasStops) {
                if (maxPulse < 1 || maxPulse > kFlipperPowerMaxPulseMs) {
                    error(*output, "maxPulseTime",
                          "a flipper power winding needs a maximum pulse time of 1 to " +
                              std::to_string(kFlipperPowerMaxPulseMs) +
                              " ms for when its end-of-stroke contact fails; WPC used 30 to 40");
                }
                continue;
            }
            const bool holds = model::intField(fields, "holdPower") > 0 &&
                               model::intField(fields, "holdPowerActivationTime") > 0;
            if (maxPulse < 1 && !holds) {
                error(*output, "maxPulseTime",
                      "nothing bounds this coil: with no maximum pulse time and no hold power a "
                      "coil left on burns; set one, or mark it as a hold winding or dual-wound");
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
                          "switch " + numberText(*device) +
                              " is on another board; with the boards driving the flippers, "
                              "ppuc refuses a flipper whose button or end-of-stroke switch is "
                              "not on its own board");
                } else {
                    warning(*output, field,
                            "switch " + numberText(*device) +
                                " is on another board: it reaches this one over the bus, a bus "
                                "cycle later than a switch of its own");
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
                      std::string("a game has one ") + (lamp ? "lamp" : "switch") +
                          " matrix; only the first is written");
            }
            for (const Component* matrix : matrices) {
                const Component* board = referenced(*matrix, "board");
                if (!board) {
                    error(*matrix, "board", "is on no board");
                    continue;
                }
                const std::string type = model::textField(board->fields, "type");
                const int rows = static_cast<int>(model::intField(matrix->fields, "rows"));
                const std::string refusal = model::matrixRefusal(type, lamp, rows);
                if (!refusal.empty()) {
                    error(*matrix, "rows", refusal);
                    continue;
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
                              "position " + std::to_string(position) +
                                  " is outside the matrix: with " + std::to_string(rows) +
                                  " rows on " + (type.empty() ? "IO_16_8_1" : type) +
                                  " the positions are 0 to " + std::to_string(positions - 1));
                    }
                    if (!taken.emplace(position, child).second) {
                        error(*child, "port",
                              "position " + std::to_string(position) + " is taken by " +
                                  model::textField(taken[position]->fields, "description"));
                    }
                }
            }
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
                            "position " + std::to_string(position) + " is beyond the " +
                                std::to_string(amount) + " LEDs of " +
                                model::textField(string->fields, "description"));
                }
                const auto [it, inserted] = positions.emplace(position, led);
                if (!inserted && model::textField(led->fields, "ledRole") != "segment" &&
                    model::textField(it->second->fields, "ledRole") != "segment") {
                    error(*led, "ledNumber",
                          "position " + std::to_string(position) + " of the string is taken by " +
                              model::textField(it->second->fields, "description"));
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
                              "the trigger needs what triggers it, its number and its value; "
                              "clear all three for an effect only rules start");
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
                          "segment " + std::to_string(segmentNumber) + " (" + std::to_string(from) +
                              "-" + std::to_string(to) + ") is not within the " +
                              std::to_string(amount) + " LEDs of the string");
                }
                if (!numbers.insert(segmentNumber).second) {
                    error(*string, "segments",
                          "segment number " + std::to_string(segmentNumber) + " is used twice");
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
                    error(*effect, "colors", "an LED effect needs one to three colors");
                }
                // An effect names its segment by the segment's number (the firmware's
                // setSegment()); 0 without segments is the whole string.
                const int64_t segment = model::intField(effect->fields, "segment");
                if ((count > 0 || segment != 0) && !numbers.count(segment)) {
                    warning(*effect, "segment",
                            "segment " + std::to_string(segment) +
                                " is not a segment of the string " +
                                model::textField(string->fields, "description"));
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
                warning(*slide, "text", "neither a picture nor words: the slide is left out");
            }
            if (!image.empty() &&
                !assets.count(std::string(runtime::kSlidesFolder) + "/" + image)) {
                warning(*slide, "image", "the picture " + image + " is not in the game");
            }
            const Value* markers = slide->fields.find("markers");
            if (markers && markers->isList() && !markers->items().empty() && image.empty()) {
                warning(*slide, "markers", "markers without a picture are not shown");
            }
        }
    }

    std::set<int64_t> numbersOf(std::initializer_list<ComponentKind> kinds) const
    {
        std::set<int64_t> numbers;
        for (const ComponentKind kind : kinds) {
            for (const Component* component : active(kind)) {
                numbers.insert(model::intField(component->fields, "number", -1));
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
        for (const Component* output : active(ComponentKind::Output)) {
            const int64_t number = model::intField(output->fields, "number", -1);
            (model::textField(output->fields, "type") == "lamp" ? lamps : coils).insert(number);
        }

        for (const Source& source : sources) {
            const Component& rule = *source.rule;
            if (const auto syntax = luaSyntaxError(*source.lua)) {
                m_issues.push_back({Severity::Error, rule.id, "lua",
                                    lineText(syntax->line) + syntax->message, syntax->line});
            }
            for (const LuaApiUse& use : uses[&rule]) {
                checkUse(rule, use, defined, switches, coils, lamps);
            }
        }
    }

    static std::string lineText(int line)
    {
        return line > 0 ? "line " + std::to_string(line) + ": " : std::string();
    }

    void luaWarning(const Component& rule, int line, const std::string& message)
    {
        m_issues.push_back({Severity::Warning, rule.id, "lua", lineText(line) + message, line});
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
                luaWarning(rule, use.line, "ppuc never calls " + use.name);
            }
            return;
        }
        const model::LuaFunction* function = model::findLuaFunction(use.name);
        if (!function) {
            if (use.called && !model::findLuaHandler(use.name) && !defined.count(use.name)) {
                luaWarning(rule, use.line, "ppuc has no function " + use.name);
            }
            return;
        }
        if (!use.firstInteger) {
            return;
        }
        const int64_t number = *use.firstInteger;
        const auto missing = [&](const std::set<int64_t>& numbers, const char* what) {
            if (!numbers.count(number)) {
                luaWarning(rule, use.line,
                           use.name + "(" + std::to_string(number) + "): the game has no " + what +
                               " " + std::to_string(number));
            }
        };
        switch (function->first) {
        case model::LuaArgument::Switch:
            missing(switches, "switch");
            break;
        case model::LuaArgument::Coil:
            missing(coils, "coil");
            break;
        case model::LuaArgument::Lamp:
            missing(lamps, "lamp");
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
    return Checker(game).run();
}

} // namespace ppucconfig::validate
