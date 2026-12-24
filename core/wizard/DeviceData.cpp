#include "wizard/DeviceData.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <set>

#include "io/Json.h"
#include "wizard/Platform.h"

namespace ppucconfig::wizard {

using value::Value;

namespace {

const std::vector<std::string> kSections = {"game",    "switches", "coils", "flippers",
                                            "flashers", "lamps",    "gi",    "diagrams"};
const std::vector<std::string> kGameKeys = {"title", "platform", "rom"};
const std::vector<std::string> kSwitchKeys = {"number",   "description", "opto",    "direct",
                                              "location", "button",      "position"};
const std::vector<std::string> kCoilKeys = {"number",         "description", "class",
                                            "type",           "location",    "fastFlipSwitch",
                                            "holdWinding",    "position",    "endSwitches",
                                            "held",           "voltage"};
const std::vector<std::string> kFlipperKeys = {"name", "position", "powerCoil", "holdCoil"};
const std::vector<std::string> kLedKeys = {"number", "description", "location", "position"};
const std::vector<std::string> kFlasherKeys = {"number", "description", "location", "position",
                                               "leds"};
const std::vector<std::string> kLocations = {kLocationPlayfield, kLocationCabinet,
                                             kLocationBackbox};

std::string joined(const std::vector<std::string>& items, const std::string& separator = ", ")
{
    std::string text;
    for (const std::string& item : items) {
        text += (text.empty() ? "" : separator) + item;
    }
    return text;
}

bool contains(const std::vector<std::string>& items, const std::string& item)
{
    return std::find(items.begin(), items.end(), item) != items.end();
}

std::string trimmed(const std::string& text)
{
    std::size_t first = 0;
    std::size_t last = text.size();
    while (first < last && std::isspace(static_cast<unsigned char>(text[first]))) {
        ++first;
    }
    while (last > first && std::isspace(static_cast<unsigned char>(text[last - 1]))) {
        --last;
    }
    return text.substr(first, last - first);
}

// A number as JSON gives it: a whole number of zero or more, or a string of digits. Never a
// fraction: 1.5 is a misread, not a switch.
std::optional<int> toNumber(const Value* value)
{
    if (!value || !value->isScalar()) {
        return std::nullopt;
    }
    const std::string text = trimmed(value->text());
    if (value->isString()) {
        if (text.empty() || !std::all_of(text.begin(), text.end(), [](unsigned char c) {
                return std::isdigit(c) != 0;
            })) {
            return std::nullopt;
        }
    }
    const std::optional<int64_t> number = Value::plain(text).toInteger();
    if (!number || *number < 0 || *number > INT_MAX) {
        return std::nullopt;
    }
    return static_cast<int>(*number);
}

// The text of a scalar, as PHP's (string) has it; empty for null, nothing for a list or a map.
std::optional<std::string> scalarText(const Value* value)
{
    if (!value || value->isNull()) {
        return std::string();
    }
    if (!value->isScalar()) {
        return std::nullopt;
    }
    return value->text();
}

std::string numberText(double value)
{
    // As config-tool shows a coordinate in a message: three places, no trailing zeros.
    char text[32];
    std::snprintf(text, sizeof(text), "%.3f", value);
    std::string shown = text;
    while (shown.back() == '0') {
        shown.pop_back();
    }
    if (shown.back() == '.') {
        shown.pop_back();
    }
    return shown;
}

class Parser {
public:
    ParseResult run(const std::string& json)
    {
        ParseResult result;
        const io::YamlParseResult parsed = io::parseJson(json);
        if (!parsed.error.empty() || !parsed.document.isMap()) {
            m_errors.push_back(
                parsed.error.empty()
                    ? text::message(QT_TRANSLATE_NOOP(
                          "ppucconfig::core", "The input is not valid JSON: it is not an object."))
                    : text::message(
                          QT_TRANSLATE_NOOP("ppucconfig::core", "The input is not valid JSON: %1."),
                          parsed.error));
            return finish(result);
        }
        const Value& document = parsed.document;
        for (const Value::Member& member : document.members()) {
            if (!contains(kSections, member.first)) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "Unknown top-level section \"%1\"."),
                    member.first));
            }
        }

        DeviceData data;
        if (!parseGame(document.find("game"), data.game)) {
            return finish(result);
        }
        const std::string& platform = data.game.platform;
        data.switches = parseSwitches(list(document, "switches"), platform, data.skippedTexts);
        data.skipped = text::render(data.skippedTexts);
        data.coils = parseCoils(list(document, "coils"));
        data.flippers = parseFlippers(list(document, "flippers"), platform);
        data.flashers = parseLeds(list(document, "flashers"), "flashers", kFlasherKeys);
        data.lamps = parseLeds(list(document, "lamps"), "lamps");
        data.gi = parseLeds(list(document, "gi"), "gi");
        data.diagrams = parseDiagrams(document.find("diagrams"));

        checkFlipperSwitchesFree(data);
        checkFlipperCoilsExist(data);
        checkFastFlipSwitchesExist(data);
        if (m_errors.empty()) {
            renumberFlipperCoils(data);
        }
        if (m_errors.empty()) {
            renumberAuxDrivers(data);
        }
        if (m_errors.empty()) {
            data.game.platform = std::string(projectPlatform(data.game.platform));
            result.data = std::move(data);
        }
        return finish(result);
    }

private:
    ParseResult& finish(ParseResult& result)
    {
        result.errors = text::render(m_errors);
        result.errorTexts = std::move(m_errors);
        return result;
    }

    // How messages name an entry: "coils[3] ("Knocker")".
    static text::Message named(const std::string& path, const std::string& description)
    {
        return text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 (\"%2\")"), path,
                             description);
    }

    // A section's entries; an empty object counts as an empty list, as PHP decodes both alike.
    std::vector<const Value*> list(const Value& document, const std::string& section)
    {
        std::vector<const Value*> entries;
        const Value* value = document.find(section);
        if (!value || value->isNull() || (value->isMap() && value->members().empty())) {
            return entries;
        }
        if (!value->isList()) {
            m_errors.push_back(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "\"%1\" must be a list of objects."),
                section));
            return entries;
        }
        for (const Value& item : value->items()) {
            entries.push_back(&item);
        }
        return entries;
    }

    void rejectUnknownKeys(const Value& item, const std::vector<std::string>& allowed,
                           const std::string& path)
    {
        for (const Value::Member& member : item.members()) {
            if (!contains(allowed, member.first)) {
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1 has unknown key \"%2\". Allowed: %3."),
                                  path, member.first, joined(allowed)));
            }
        }
    }

    std::optional<int> requireNumber(const Value& item, const std::string& path)
    {
        const std::optional<int> number = toNumber(item.find("number"));
        if (!number) {
            m_errors.push_back(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "%1 has no usable number."), path));
        }
        return number;
    }

    std::optional<std::string> requireDescription(const Value& item, const std::string& path)
    {
        const std::optional<std::string> text = scalarText(item.find("description"));
        const std::string description = text ? trimmed(*text) : std::string();
        if (description.empty()) {
            m_errors.push_back(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "%1 has no description."), path));
            return std::nullopt;
        }
        return description;
    }

    // A flag: absent or null is false. Only true and false (or 1 and 0) are read; config-tool
    // took anything PHP casts to a bool, which let "no" mean yes.
    std::optional<bool> flag(const Value& item, const std::string& key, const std::string& path,
                             const std::string& description)
    {
        const Value* value = item.find(key);
        if (!value || value->isNull()) {
            return false;
        }
        if (value->isScalar() && !value->isString()) {
            if (value->text() == "true" || value->text() == "1") {
                return true;
            }
            if (value->text() == "false" || value->text() == "0") {
                return false;
            }
        }
        m_errors.push_back(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "%1 has %2 \"%3\". Expected true or false."),
            named(path, description), key, value->isScalar() ? value->text() : std::string("...")));
        return std::nullopt;
    }

    std::optional<std::string> parseLocation(const Value& item, const std::string& path,
                                             const std::string& fallback)
    {
        const Value* value = item.find("location");
        const std::optional<std::string> text =
            value && !value->isNull() ? scalarText(value) : fallback;
        const std::string location = text.value_or("...");
        if (!contains(kLocations, location)) {
            m_errors.push_back(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "%1 has location \"%2\". Expected one of: %3."),
                              path, location, joined(kLocations)));
            return std::nullopt;
        }
        return location;
    }

    // An optional position: nothing when there is none (most manuals have no location pages),
    // false when there is one that makes no sense.
    bool parsePosition(const Value& item, const std::string& path, const std::string& description,
                       std::optional<Point>& position)
    {
        const Value* value = item.find("position");
        if (!value || value->isNull()) {
            return true;
        }
        auto fail = [&](text::Message why) {
            m_errors.push_back(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 has a bad position: %2."),
                              named(path, description), std::move(why)));
            return false;
        };
        if (!value->isMap() || !value->find("x") || !value->find("y")) {
            return fail(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "a position needs both x and y")));
        }
        double coordinates[2] = {0.0, 0.0};
        for (int axis = 0; axis < 2; ++axis) {
            const char* name = axis == 0 ? "x" : "y";
            const Value* coordinate = value->find(name);
            const std::optional<double> number =
                coordinate->isScalar() ? coordinate->toDouble() : std::nullopt;
            if (!number || !std::isfinite(*number)) {
                return fail(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not a number"), name));
            }
            if (*number < 0.0 || *number > 1.0) {
                return fail(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1 is %2; positions are fractions of the "
                                                    "playfield, from 0 to 1"),
                                  name, numberText(*number)));
            }
            coordinates[axis] = *number;
        }
        position = Point{coordinates[0], coordinates[1]};
        return true;
    }

    bool parseGame(const Value* game, GameInfo& info)
    {
        if (!game || !game->isMap()) {
            m_errors.push_back(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core", "The \"game\" section is missing.")));
            return false;
        }
        rejectUnknownKeys(*game, kGameKeys, "game");
        info.title = trimmed(scalarText(game->find("title")).value_or(""));
        if (info.title.empty()) {
            m_errors.push_back(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "game.title is required.")));
        }
        info.platform = trimmed(scalarText(game->find("platform")).value_or(""));
        if (info.platform.empty()) {
            m_errors.push_back(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "game.platform is required.")));
        } else if (!isKnownPlatform(info.platform)) {
            // The entries that need the platform's numbers would fail below; this says why.
            m_errors.push_back(text::message(
                QT_TRANSLATE_NOOP(
                    "ppucconfig::core",
                    "Platform \"%1\" has no direct-switch or flipper-button numbers defined. "
                    "Add them to the wizard's platform table before importing a game that uses "
                    "them."),
                info.platform));
        }
        info.rom = trimmed(scalarText(game->find("rom")).value_or(""));
        return m_errors.empty();
    }

    std::vector<SwitchEntry> parseSwitches(const std::vector<const Value*>& items,
                                           const std::string& platform,
                                           std::vector<text::Message>& skipped)
    {
        std::vector<SwitchEntry> parsed;
        std::map<int, std::string> seen;
        for (std::size_t index = 0; index < items.size(); ++index) {
            const std::string path = "switches[" + std::to_string(index) + "]";
            const Value& item = *items[index];
            if (!item.isMap()) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not an object."), path));
                continue;
            }
            rejectUnknownKeys(item, kSwitchKeys, path);
            const std::optional<int> number = requireNumber(item, path);
            const std::optional<std::string> description = requireDescription(item, path);
            if (!number || !description) {
                continue;
            }
            if (const auto it = seen.find(*number); it != seen.end()) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "%1 reuses switch number %2, already used by \"%3\"."),
                    named(path, *description), *number, it->second));
                continue;
            }
            seen.emplace(*number, *description);

            SwitchEntry entry;
            entry.number = *number;
            entry.description = *description;
            const std::optional<bool> direct = flag(item, "direct", path, *description);
            const std::optional<bool> opto = flag(item, "opto", path, *description);
            const std::optional<bool> button = flag(item, "button", path, *description);
            if (!direct || !opto || !button) {
                continue;
            }
            entry.direct = *direct;
            entry.opto = *opto;
            entry.button = *button;
            if (entry.direct && !directSwitches(platform).count(*number)) {
                std::vector<std::string> numbers;
                for (const auto& known : directSwitches(platform)) {
                    numbers.push_back(std::to_string(known.first));
                }
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1 is marked direct but %2 is not a %3 "
                                                    "direct switch number. Expected one of: "
                                                    "%4."),
                                  named(path, *description), *number, platform, joined(numbers)));
                continue;
            }
            const std::optional<std::string> location =
                parseLocation(item, path, entry.direct ? kLocationCabinet : kLocationPlayfield);
            if (!location) {
                continue;
            }
            entry.location = *location;

            // The original CPU used an always-closed switch to prove the matrix was being read.
            // Nothing in PPUC reads it; creating it would spend a pin on nothing.
            std::string lower = *description;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower == "always closed") {
                skipped.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1, which ppuc-pinmame does not use"),
                    named(path, *description)));
                continue;
            }
            if (!parsePosition(item, path, *description, entry.position)) {
                continue;
            }
            m_switchPaths[entry.number] = named(path, entry.description);
            parsed.push_back(std::move(entry));
        }
        return parsed;
    }

    std::vector<CoilEntry> parseCoils(const std::vector<const Value*>& items)
    {
        std::vector<CoilEntry> parsed;
        std::map<int, std::string> seen;
        for (std::size_t index = 0; index < items.size(); ++index) {
            const std::string path = "coils[" + std::to_string(index) + "]";
            const Value& item = *items[index];
            if (!item.isMap()) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not an object."), path));
                continue;
            }
            rejectUnknownKeys(item, kCoilKeys, path);
            const std::optional<int> number = requireNumber(item, path);
            const std::optional<std::string> description = requireDescription(item, path);
            if (!number || !description) {
                continue;
            }
            const text::Message where = named(path, *description);
            if (const auto it = seen.find(*number); it != seen.end()) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "%1 reuses coil number %2, already used by \"%3\"."),
                    where, *number, it->second));
                continue;
            }
            seen.emplace(*number, *description);

            CoilEntry entry;
            entry.number = *number;
            entry.description = *description;
            entry.coilClass = scalarText(item.find("class")).value_or("");
            if (!isKnownCoilClass(entry.coilClass)) {
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1 has solenoid type \"%2\". Expected one "
                                                    "of: %3. This decides the drive power, so it "
                                                    "is not guessed."),
                                  where, entry.coilClass, joined(coilClasses())));
                continue;
            }
            const Value* type = item.find("type");
            entry.type = type && !type->isNull() ? scalarText(type).value_or("") : "coil";
            if (!contains(coilTypes(), entry.type)) {
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1 has device type \"%2\". Expected one of: "
                                                    "%3. A flasher is an LED in a stripe, not a "
                                                    "PWM output."),
                                  where, entry.type, joined(coilTypes())));
                continue;
            }
            const std::optional<std::string> location =
                parseLocation(item, path, kLocationPlayfield);
            if (!location) {
                continue;
            }
            entry.location = *location;
            if (const Value* fastFlip = item.find("fastFlipSwitch")) {
                entry.fastFlipSwitch = toNumber(fastFlip);
                if (!entry.fastFlipSwitch) {
                    m_errors.push_back(
                        text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                        "%1 has a non-numeric fastFlipSwitch."),
                                      where));
                    continue;
                }
            }
            if (const Value* ends = item.find("endSwitches"); ends && !ends->isNull()) {
                // PHP's (array) made a single number a list of one; so does this.
                std::vector<const Value*> values;
                if (ends->isList()) {
                    for (const Value& end : ends->items()) {
                        values.push_back(&end);
                    }
                } else {
                    values.push_back(ends);
                }
                bool bad = false;
                for (const Value* end : values) {
                    const std::optional<int> endNumber = toNumber(end);
                    if (!endNumber) {
                        m_errors.push_back(text::message(
                            QT_TRANSLATE_NOOP("ppucconfig::core",
                                              "%1 has a non-numeric endSwitches entry."),
                            where));
                        bad = true;
                        break;
                    }
                    entry.endSwitches.push_back(*endNumber);
                }
                if (bad) {
                    continue;
                }
            }
            if (!parsePosition(item, path, *description, entry.position)) {
                continue;
            }
            const std::optional<bool> hold = flag(item, "holdWinding", path, *description);
            if (!hold) {
                continue;
            }
            entry.holdWinding = *hold;
            const std::optional<bool> held = flag(item, "held", path, *description);
            if (!held) {
                continue;
            }
            entry.held = *held;
            if (const Value* voltage = item.find("voltage"); voltage && !voltage->isNull()) {
                entry.voltage = toNumber(voltage);
                if (!entry.voltage || *entry.voltage <= 0) {
                    m_errors.push_back(text::message(
                        QT_TRANSLATE_NOOP("ppucconfig::core",
                                          "%1 has a voltage that is no positive whole number."),
                        where));
                    continue;
                }
            }
            parsed.push_back(std::move(entry));
        }
        return parsed;
    }

    std::vector<FlipperEntry> parseFlippers(const std::vector<const Value*>& items,
                                            const std::string& platform)
    {
        std::vector<FlipperEntry> parsed;
        std::map<std::string, std::string> seenPosition;
        for (std::size_t index = 0; index < items.size(); ++index) {
            const std::string path = "flippers[" + std::to_string(index) + "]";
            const Value& item = *items[index];
            if (!item.isMap()) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not an object."), path));
                continue;
            }
            rejectUnknownKeys(item, kFlipperKeys, path);
            const std::string name = trimmed(scalarText(item.find("name")).value_or(""));
            if (name.empty()) {
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1 has no name."), path));
                continue;
            }
            const text::Message where = named(path, name);
            const std::optional<int> power = toNumber(item.find("powerCoil"));
            const std::optional<int> hold = toNumber(item.find("holdCoil"));
            if (!power || !hold) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "%1 needs both powerCoil and holdCoil numbers."),
                    where));
                continue;
            }
            // The channel - and with it the button and end-of-stroke switch the ROM reads - is
            // the driver's, so it follows from the power winding's number, not from where the
            // flipper sits: Road Show's upper left flipper is on WPC's upper right channel.
            // A "position" in the input is the flipper's place and named only.
            const std::optional<std::string> channel = flipperChannelOf(platform, *power);
            const std::optional<int> button =
                channel ? flipperButtonNumber(platform, *channel) : std::nullopt;
            if (!button) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "%1 has powerCoil %2, which is no flipper power winding on "
                                      "%3."),
                    where, *power, platform));
                continue;
            }
            const std::string position = *channel;
            if (const auto it = seenPosition.find(position); it != seenPosition.end()) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "%1 is on the same flipper channel as \"%2\"."),
                    where, it->second));
                continue;
            }
            seenPosition.emplace(position, name);
            if (*power == *hold) {
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1 uses %2 for both windings. They are two "
                                                    "separate outputs."),
                                  where, *power));
                continue;
            }
            FlipperEntry entry;
            entry.name = name;
            entry.position = position;
            entry.buttonSwitch = *button;
            // Known whenever the button is: both come from the same platform table.
            entry.eosSwitch = flipperEosNumber(platform, position).value_or(0);
            entry.powerCoil = *power;
            entry.holdCoil = *hold;
            parsed.push_back(std::move(entry));
        }
        return parsed;
    }

    std::vector<LedEntry> parseLeds(const std::vector<const Value*>& items,
                                    const std::string& section,
                                    const std::vector<std::string>& keys = kLedKeys)
    {
        const bool flashers = &keys == &kFlasherKeys;
        std::vector<LedEntry> parsed;
        std::map<int, std::string> seen;
        for (std::size_t index = 0; index < items.size(); ++index) {
            const std::string path = section + "[" + std::to_string(index) + "]";
            const Value& item = *items[index];
            if (!item.isMap()) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "%1 is not an object."), path));
                continue;
            }
            rejectUnknownKeys(item, keys, path);
            const std::optional<int> number = requireNumber(item, path);
            const std::optional<std::string> description = requireDescription(item, path);
            if (!number || !description) {
                continue;
            }
            if (const auto it = seen.find(*number); it != seen.end()) {
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1 reuses number %2, already used by \"%3\"."),
                                  named(path, *description), *number, it->second));
                continue;
            }
            seen.emplace(*number, *description);
            LedEntry entry;
            entry.number = *number;
            entry.description = *description;
            const std::optional<std::string> location =
                parseLocation(item, path, kLocationPlayfield);
            if (!location) {
                continue;
            }
            entry.location = *location;
            if (!parsePosition(item, path, *description, entry.position)) {
                continue;
            }
            if (flashers) {
                entry.leds = kFlasherLeds;
                if (const Value* leds = item.find("leds"); leds && !leds->isNull()) {
                    const std::optional<int> count = toNumber(leds);
                    if (!count || *count < 1 || *count > kMaxFlasherLeds) {
                        m_errors.push_back(text::message(
                            QT_TRANSLATE_NOOP("ppucconfig::core",
                                              "%1 has \"leds\" that is no whole number from 1 "
                                              "to %2."),
                            named(path, *description), kMaxFlasherLeds));
                        continue;
                    }
                    entry.leds = *count;
                }
            }
            parsed.push_back(std::move(entry));
        }
        return parsed;
    }

    std::map<std::string, Corners> parseDiagrams(const Value* diagrams)
    {
        std::map<std::string, Corners> parsed;
        std::vector<std::string> keys;
        for (const DiagramKind& kind : diagramKinds()) {
            keys.push_back(kind.key);
        }
        if (!diagrams || diagrams->isNull() || (diagrams->isList() && diagrams->items().empty())) {
            return parsed;
        }
        if (!diagrams->isMap()) {
            m_errors.push_back(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "\"diagrams\" must be an object keyed by %1."),
                              joined(keys)));
            return parsed;
        }
        rejectUnknownKeys(*diagrams, keys, "diagrams");
        for (const DiagramKind& kind : diagramKinds()) {
            const Value* corners = diagrams->find(kind.key);
            if (!corners) {
                continue;
            }
            text::Message error;
            if (std::optional<Corners> read = cornersFromValue(*corners, nullptr, &error)) {
                parsed.emplace(kind.key, *read);
            } else {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core", "diagrams.%1 has bad corners: %2."),
                    kind.key, std::move(error)));
            }
        }
        return parsed;
    }

    // The tool creates each flipper's button and end-of-stroke switch itself; a switch of the
    // list on one of those numbers would be a second switch with it. config-tool let the
    // flipper's switch win and dropped the listed one without a word.
    void checkFlipperSwitchesFree(const DeviceData& data)
    {
        for (const FlipperEntry& flipper : data.flippers) {
            for (const auto& [number, pattern] :
                 {std::pair{flipper.buttonSwitch,
                            QT_TRANSLATE_NOOP(
                                "ppucconfig::core",
                                "%1 has number %2, which the tool gives to the button switch of "
                                "flipper \"%3\". Leave flipper switches out of the switch "
                                "list.")},
                  std::pair{flipper.eosSwitch,
                            QT_TRANSLATE_NOOP(
                                "ppucconfig::core",
                                "%1 has number %2, which the tool gives to the end-of-stroke "
                                "switch of flipper \"%3\". Leave flipper switches out of the "
                                "switch list.")}}) {
                if (const auto it = m_switchPaths.find(number); it != m_switchPaths.end()) {
                    m_errors.push_back(text::message(pattern, it->second, number, flipper.name));
                }
            }
        }
    }

    // A flipper naming coils that are not in the coil list builds nothing.
    void checkFlipperCoilsExist(const DeviceData& data)
    {
        std::set<int> numbers;
        for (const CoilEntry& coil : data.coils) {
            numbers.insert(coil.number);
        }
        for (const FlipperEntry& flipper : data.flippers) {
            for (const auto& [key, number] :
                 {std::pair{"powerCoil", flipper.powerCoil},
                  std::pair{"holdCoil", flipper.holdCoil}}) {
                if (!numbers.count(number)) {
                    m_errors.push_back(
                        text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                        "Flipper \"%1\" names %2 %3, which is not "
                                                        "in the coils section."),
                                      flipper.name, key, number));
                }
            }
        }
    }

    // A fast-flip or end switch that does not exist cannot share a board with its coil.
    void checkFastFlipSwitchesExist(const DeviceData& data)
    {
        std::set<int> numbers;
        for (const SwitchEntry& entry : data.switches) {
            numbers.insert(entry.number);
        }
        for (const FlipperEntry& flipper : data.flippers) {
            numbers.insert(flipper.buttonSwitch);
        }
        for (const CoilEntry& coil : data.coils) {
            if (coil.fastFlipSwitch && !numbers.count(*coil.fastFlipSwitch)) {
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "Coil %1 (\"%2\") uses switch %3 for fast "
                                                    "flip, which is not in the switches "
                                                    "section."),
                                  coil.number, coil.description, *coil.fastFlipSwitch));
            }
            for (const int end : coil.endSwitches) {
                if (!numbers.count(end)) {
                    m_errors.push_back(
                        text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                        "Coil %1 (\"%2\") names switch %3 as an "
                                                        "end position, which is not in the "
                                                        "switches section."),
                                      coil.number, coil.description, end));
                }
            }
        }
    }

    // Moves the flipper windings from the manual's numbers to PinMAME's. The input carries the
    // manual's, because those can be checked against the page.
    void renumberFlipperCoils(DeviceData& data)
    {
        std::map<int, int> moved;
        for (FlipperEntry& flipper : data.flippers) {
            for (int* number : {&flipper.powerCoil, &flipper.holdCoil}) {
                const int driven = flipperCoilNumber(data.game.platform, *number);
                if (driven != *number) {
                    moved[*number] = driven;
                    *number = driven;
                }
            }
        }
        if (moved.empty()) {
            return;
        }
        std::map<int, std::string> kept;
        for (const CoilEntry& coil : data.coils) {
            if (!moved.count(coil.number)) {
                kept[coil.number] = coil.description;
            }
        }
        for (CoilEntry& coil : data.coils) {
            const auto it = moved.find(coil.number);
            if (it == moved.end()) {
                continue;
            }
            if (const auto taken = kept.find(it->second); taken != kept.end()) {
                m_errors.push_back(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "Coil %1 (\"%2\") is a flipper winding "
                                                    "PinMAME drives as %3, which \"%4\" already "
                                                    "uses."),
                                  coil.number, coil.description, it->second, taken->second));
            }
            coil.number = it->second;
        }
    }

    // Moves the outputs of an auxiliary driver board, coils and flashers alike, from the manual's
    // numbers to PinMAME's (WPC's 8-driver board: 37-44 to 51-58; WPC-95: 37-40 to 41-44).
    void renumberAuxDrivers(DeviceData& data)
    {
        const std::string& platform = data.game.platform;
        // Every solenoid number in use that does not move, to its description.
        std::map<int, std::string> kept;
        auto keep = [&](int number, const std::string& description) {
            if (auxDriverNumber(platform, number) == number) {
                kept.emplace(number, description);
            }
        };
        for (const CoilEntry& coil : data.coils) {
            keep(coil.number, coil.description);
        }
        for (const FlipperEntry& flipper : data.flippers) {
            keep(flipper.powerCoil, flipper.name);
            keep(flipper.holdCoil, flipper.name);
        }
        for (const LedEntry& flasher : data.flashers) {
            keep(flasher.number, flasher.description);
        }
        auto move = [&](int& number, const std::string& description) {
            const int driven = auxDriverNumber(platform, number);
            if (driven == number) {
                return;
            }
            if (const auto taken = kept.find(driven); taken != kept.end()) {
                m_errors.push_back(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "%1 (\"%2\") is on the auxiliary driver board, which "
                                      "PinMAME drives as %3, and \"%4\" already uses %3."),
                    number, description, driven, taken->second));
                return;
            }
            number = driven;
        };
        for (CoilEntry& coil : data.coils) {
            move(coil.number, coil.description);
        }
        for (LedEntry& flasher : data.flashers) {
            move(flasher.number, flasher.description);
        }
    }

    std::vector<text::Message> m_errors;
    // Each parsed switch's number to how messages name it.
    std::map<int, text::Message> m_switchPaths;
};

} // namespace

ParseResult parseDeviceData(const std::string& json)
{
    return Parser().run(json);
}

} // namespace ppucconfig::wizard
