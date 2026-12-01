#include "wizard/GameBuilder.h"

#include <algorithm>
#include <cctype>
#include <optional>

#include "model/BoardTypes.h"
#include "model/Schema.h"
#include "runtime/RuntimePart.h"
#include "wizard/Platform.h"

namespace ppucconfig::wizard {

using model::Component;
using model::ComponentKind;
using value::Value;

namespace {

std::string plural(int count, const std::string& one, const std::string& many)
{
    return std::to_string(count) + " " + (count == 1 ? one : many);
}

const char* ledRoleName(LedRole role)
{
    switch (role) {
    case LedRole::Lamp:
        return "lamp";
    case LedRole::Flasher:
        return "flasher";
    case LedRole::Gi:
        return "gi";
    }
    return "lamp";
}

class Builder {
public:
    Builder(const DeviceData& devices, const BuildOptions& options)
        : m_devices(devices),
          m_options(options)
    {
    }

    WizardBuild run()
    {
        WizardBuild build;
        build.plan = allocateHardware(m_devices);
        const Plan& plan = build.plan;
        build.game = runtime::newGame(m_devices.game.title);
        model::Game& game = build.game;
        Value& fields = game.game().fields;
        if (!m_options.sourceJson.empty()) {
            fields.set("wizardSource", Value::string(m_options.sourceJson));
        }
        model::setFieldAt(fields, std::string(runtime::kGameIoBoards) + ".platform",
                          Value::plain(m_devices.game.platform));
        if (!m_devices.game.rom.empty()) {
            model::setFieldAt(fields, std::string(runtime::kGameIni) + ".Game.Rom",
                              Value::string(m_devices.game.rom));
        }

        addComponents(game, plan);
        addLocationPages(game, build);

        build.counts = {static_cast<int>(plan.boards.size()),
                        static_cast<int>(plan.switches.size()),
                        static_cast<int>(plan.coils.size()), static_cast<int>(plan.strings.size()),
                        0};
        for (const PlannedString& string : plan.strings) {
            build.counts.leds += static_cast<int>(string.leds.size());
        }
        build.heading = m_devices.game.title + " (" + m_devices.game.platform +
                        ") will be created with:";
        build.willCreate.insert(
            build.willCreate.begin(),
            {plural(build.counts.boards, "I/O board", "I/O boards"),
             plural(build.counts.switches, "switch", "switches"),
             plural(build.counts.outputs, "PWM device", "PWM devices"),
             plural(build.counts.ledStrings, "LED stripe", "LED stripes")});

        for (const PlannedBoard& board : plan.boards) {
            BoardSummary summary{board.index, board.description, 0, 0, {}};
            for (const PlannedSwitch& entry : plan.switches) {
                summary.switches += entry.board == board.index ? 1 : 0;
            }
            for (const PlannedCoil& coil : plan.coils) {
                summary.outputs += coil.board == board.index ? 1 : 0;
            }
            for (const PlannedString& string : plan.strings) {
                if (string.board == board.index && summary.ledString.empty()) {
                    summary.ledString = string.label;
                }
            }
            build.boards.push_back(std::move(summary));
        }
        for (const FlipperEntry& flipper : m_devices.flippers) {
            FlipperSummary summary{flipper.name, flipper.buttonSwitch, {}};
            auto add = [&](int board) {
                if (std::find(summary.boards.begin(), summary.boards.end(), board) ==
                    summary.boards.end()) {
                    summary.boards.push_back(board);
                }
            };
            for (const PlannedSwitch& entry : plan.switches) {
                if (entry.flipper == flipper.name) {
                    add(entry.board);
                }
            }
            for (const PlannedCoil& coil : plan.coils) {
                if (coil.flipper == flipper.name) {
                    add(coil.board);
                }
            }
            build.flippers.push_back(std::move(summary));
        }

        build.notes = plan.notes;
        for (const std::string& skipped : m_devices.skipped) {
            build.notes.push_back("Not created: " + skipped + ".");
        }
        if (!m_devices.flippers.empty()) {
            build.notes.push_back(
                "Each flipper power winding is cut by its end-of-stroke contact, on the same "
                "board so the board acts on it itself. The " +
                std::to_string(kFlipperPowerMaxPulseTimeMs) +
                " ms maximum pulse time is the backstop for a contact that never closes, which "
                "is what WPC used it for too. Nothing cuts the hold winding: that is what keeps "
                "the finger up once it is there.");
        }
        build.notes.insert(build.notes.end(), m_warnings.begin(), m_warnings.end());
        return build;
    }

private:
    // The components in the order config-tool's content import adds them: the boards, the
    // switches and outputs by number across all boards, then each board's LED string followed
    // by its LEDs by number.
    void addComponents(model::Game& game, const Plan& plan)
    {
        std::map<int, std::string> boardIds;
        std::map<int, std::string> boardTypes;
        for (const PlannedBoard& board : plan.boards) {
            Value fields = Value::map();
            fields.set("description", Value::string(board.description));
            fields.set("number", Value::integer(board.index));
            fields.set("type", Value::plain(board.type));
            const Component& added = game.add(ComponentKind::Board, std::move(fields));
            boardIds[board.index] = added.id;
            boardTypes[board.index] = board.type;
        }
        auto port = [&](Value& fields, int board, int pin) {
            if (const std::optional<int> gpio = model::gpioOfConnector(boardTypes[board], pin)) {
                fields.set("port", Value::integer(*gpio));
            }
        };

        std::vector<const PlannedSwitch*> switches;
        for (const PlannedSwitch& entry : plan.switches) {
            switches.push_back(&entry);
        }
        std::stable_sort(switches.begin(), switches.end(), [](const auto* a, const auto* b) {
            return a->entry.number < b->entry.number;
        });
        std::map<int, std::string> switchIds;
        for (const PlannedSwitch* entry : switches) {
            Value fields = Value::map();
            fields.set("description", Value::string(entry->entry.description));
            fields.set("number", Value::integer(entry->entry.number));
            fields.set("board", Value::string(boardIds[entry->board]));
            port(fields, entry->board, entry->pin);
            fields.set("debounce", Value::integer(10));
            // A flipper button is the switch whose latency is the point of where it was placed.
            const bool flipperButton = entry->role == SwitchRole::FlipperButton;
            fields.set("debounceMode", Value::plain(flipperButton ? "fastFlip" : "standard"));
            if (entry->entry.button || flipperButton) {
                fields.set("button", Value::boolean(true));
            }
            if (entry->entry.position) {
                fields.set("playfield", positionToValue(*entry->entry.position));
            }
            switchIds[entry->entry.number] =
                game.add(ComponentKind::Switch, std::move(fields)).id;
        }

        std::vector<const PlannedCoil*> coils;
        for (const PlannedCoil& coil : plan.coils) {
            coils.push_back(&coil);
        }
        std::stable_sort(coils.begin(), coils.end(), [](const auto* a, const auto* b) {
            return a->entry.number < b->entry.number;
        });
        for (const PlannedCoil* coil : coils) {
            Value fields = Value::map();
            fields.set("description", Value::string(coil->entry.description));
            fields.set("type", Value::plain(coil->entry.type));
            fields.set("number", Value::integer(coil->entry.number));
            fields.set("board", Value::string(boardIds[coil->board]));
            port(fields, coil->board, coil->pin);
            fields.set("power", Value::integer(coil->power));
            fields.set("holdPower", Value::integer(0));
            fields.set("holdPowerActivationTime", Value::integer(0));
            fields.set("minPulseTime", Value::integer(coil->minPulseTime));
            fields.set("maxPulseTime", Value::integer(coil->maxPulseTime));
            const auto fastFlip = coil->entry.fastFlipSwitch
                                      ? switchIds.find(*coil->entry.fastFlipSwitch)
                                      : switchIds.end();
            fields.set("fastFlipSwitch", fastFlip != switchIds.end()
                                             ? Value::string(fastFlip->second)
                                             : Value::integer(0));
            fields.set("effects", Value());
            if (coil->holdWinding) {
                fields.set("holdWinding", Value::boolean(true));
            }
            if (coil->ignoreGameOn) {
                fields.set("ignoreGameOn", Value::boolean(true));
            }
            // Switches that cut this output when they close, as opposed to the one above that
            // runs it while closed.
            Value stops = Value::list();
            for (const int number : coil->stopSwitches) {
                if (const auto it = switchIds.find(number); it != switchIds.end()) {
                    stops.push(Value::string(it->second));
                }
            }
            if (!stops.isEmpty()) {
                fields.set("stopSwitches", std::move(stops));
            }
            if (coil->entry.position) {
                fields.set("playfield", positionToValue(*coil->entry.position));
            }
            game.add(ComponentKind::Output, std::move(fields));
        }

        for (const PlannedBoard& board : plan.boards) {
            for (const PlannedString& string : plan.strings) {
                if (string.board != board.index) {
                    continue;
                }
                Value fields = Value::map();
                fields.set("description", Value::string(string.label));
                fields.set("board", Value::string(boardIds[string.board]));
                port(fields, string.board, string.pin);
                // GRB is what the WS2812 strings of the existing games use; 50 is config-tool's
                // default brightness for a new string.
                fields.set("ledType", Value::plain("GRB"));
                fields.set("brightness", Value::integer(50));
                fields.set("amount", Value::integer(static_cast<int64_t>(string.leds.size())));
                fields.set("lightUp", Value::integer(0));
                fields.set("afterGlow", Value::integer(0));
                fields.set("segments", Value::list());
                for (const char* list : {"lamps", "flashers", "gi", "effects"}) {
                    fields.set(list, Value());
                }
                const std::string stringId =
                    game.add(ComponentKind::LedString, std::move(fields)).id;

                std::vector<const PlannedLed*> leds;
                for (const PlannedLed& led : string.leds) {
                    leds.push_back(&led);
                }
                std::stable_sort(leds.begin(), leds.end(),
                                 [](const auto* a, const auto* b) {
                                     return a->number < b->number;
                                 });
                for (const PlannedLed* led : leds) {
                    // The role is each LED's, not the string's: the cabinet string carries
                    // button lamps, backbox GI and illumination together.
                    Value ledFields = Value::map();
                    ledFields.set("string", Value::string(stringId));
                    ledFields.set("ledRole", Value::string(ledRoleName(led->role)));
                    ledFields.set("description", Value::string(led->description));
                    ledFields.set("number", Value::integer(led->number));
                    ledFields.set("ledNumber", Value::integer(led->stringPosition));
                    ledFields.set("color", Value::string("FFFFFF"));
                    if (led->playfield) {
                        ledFields.set("playfield", positionToValue(*led->playfield));
                    }
                    game.add(ComponentKind::Led, std::move(ledFields));
                }
            }
        }
    }

    // The corners of every page the JSON describes go into the game's field, picture or not; a
    // page's picture becomes an asset of the project's media, as the content import names it.
    void addLocationPages(model::Game& game, WizardBuild& build)
    {
        for (const auto& [key, corners] : m_devices.diagrams) {
            if (const DiagramKind* kind = diagramKind(key)) {
                setLocationCorners(game, kind->locationName, corners);
            }
        }
        for (const DiagramKind& kind : diagramKinds()) {
            const auto page = m_options.locationPages.find(kind.key);
            if (page == m_options.locationPages.end() || page->second.empty()) {
                continue;
            }
            const std::filesystem::path& file = page->second;
            std::string extension = file.extension().string();
            std::string lower = extension;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower != ".png" && lower != ".gif" && lower != ".jpg" && lower != ".jpeg" &&
                lower != ".webp") {
                m_warnings.push_back(std::string("The ") + kind.page + " image was not stored: " +
                                     file.filename().string() +
                                     " is not a png, gif, jpg, jpeg or webp picture.");
                continue;
            }
            std::error_code code;
            if (!std::filesystem::is_regular_file(file, code)) {
                m_warnings.push_back(std::string("The ") + kind.page +
                                     " image was not stored: " + file.string() +
                                     " cannot be read.");
                continue;
            }
            const std::string path = locationFolder() + kind.locationName + extension;
            auto& assets = game.assets();
            // One picture per page: another of the same page (with another extension) goes.
            assets.erase(std::remove_if(assets.begin(), assets.end(),
                                        [&](const model::Asset& asset) {
                                            return asset.path.rfind(locationFolder() +
                                                                        kind.locationName + ".",
                                                                    0) == 0;
                                        }),
                         assets.end());
            model::Asset asset;
            asset.path = path;
            asset.sourceFile = file;
            assets.push_back(std::move(asset));
            const bool hasCorners = m_devices.diagrams.count(kind.key) > 0;
            build.willCreate.push_back(std::string("the ") + kind.page + " image, " +
                                       (hasCorners ? "with" : "without") +
                                       " its playfield corners");
            if (!hasCorners) {
                m_warnings.push_back(std::string("The ") + kind.page +
                                     " image was stored without the corners of its playfield, "
                                     "because the JSON has no diagrams." +
                                     kind.key +
                                     ". Positions cannot be drawn on it until they are filled "
                                     "in.");
            }
        }
    }

    const DeviceData& m_devices;
    const BuildOptions& m_options;
    std::vector<std::string> m_warnings;
};

} // namespace

WizardBuild buildGame(const DeviceData& devices, const BuildOptions& options)
{
    return Builder(devices, options).run();
}

} // namespace ppucconfig::wizard
