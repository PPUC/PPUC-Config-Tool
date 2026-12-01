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
                                            "holdWinding",    "position",    "endSwitches"};
const std::vector<std::string> kFlipperKeys = {"name", "position", "powerCoil", "holdCoil"};
const std::vector<std::string> kLedKeys = {"number", "description", "location", "position"};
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

std::string inQuotes(const std::string& text)
{
    return "\"" + text + "\"";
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
            m_errors.push_back("The input is not valid JSON" +
                               (parsed.error.empty() ? std::string(": it is not an object")
                                                     : ": " + parsed.error) +
                               ".");
            result.errors = std::move(m_errors);
            return result;
        }
        const Value& document = parsed.document;
        for (const Value::Member& member : document.members()) {
            if (!contains(kSections, member.first)) {
                m_errors.push_back("Unknown top-level section " + inQuotes(member.first) + ".");
            }
        }

        DeviceData data;
        if (!parseGame(document.find("game"), data.game)) {
            result.errors = std::move(m_errors);
            return result;
        }
        const std::string& platform = data.game.platform;
        data.switches = parseSwitches(list(document, "switches"), platform, data.skipped);
        data.coils = parseCoils(list(document, "coils"));
        data.flippers = parseFlippers(list(document, "flippers"), platform);
        data.flashers = parseLeds(list(document, "flashers"), "flashers");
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
            result.data = std::move(data);
        }
        result.errors = std::move(m_errors);
        return result;
    }

private:
    // A section's entries; an empty object counts as an empty list, as PHP decodes both alike.
    std::vector<const Value*> list(const Value& document, const std::string& section)
    {
        std::vector<const Value*> entries;
        const Value* value = document.find(section);
        if (!value || value->isNull() || (value->isMap() && value->members().empty())) {
            return entries;
        }
        if (!value->isList()) {
            m_errors.push_back(inQuotes(section) + " must be a list of objects.");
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
                m_errors.push_back(path + " has unknown key " + inQuotes(member.first) +
                                   ". Allowed: " + joined(allowed) + ".");
            }
        }
    }

    std::optional<int> requireNumber(const Value& item, const std::string& path)
    {
        const std::optional<int> number = toNumber(item.find("number"));
        if (!number) {
            m_errors.push_back(path + " has no usable number.");
        }
        return number;
    }

    std::optional<std::string> requireDescription(const Value& item, const std::string& path)
    {
        const std::optional<std::string> text = scalarText(item.find("description"));
        const std::string description = text ? trimmed(*text) : std::string();
        if (description.empty()) {
            m_errors.push_back(path + " has no description.");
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
        m_errors.push_back(path + " (" + inQuotes(description) + ") has " + key + " " +
                           inQuotes(value->isScalar() ? value->text() : std::string("...")) +
                           ". Expected true or false.");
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
            m_errors.push_back(path + " has location " + inQuotes(location) +
                               ". Expected one of: " + joined(kLocations) + ".");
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
        auto fail = [&](const std::string& why) {
            m_errors.push_back(path + " (" + inQuotes(description) +
                               ") has a bad position: " + why +
                               ".");
            return false;
        };
        if (!value->isMap() || !value->find("x") || !value->find("y")) {
            return fail("a position needs both x and y");
        }
        double coordinates[2] = {0.0, 0.0};
        for (int axis = 0; axis < 2; ++axis) {
            const char* name = axis == 0 ? "x" : "y";
            const Value* coordinate = value->find(name);
            const std::optional<double> number =
                coordinate->isScalar() ? coordinate->toDouble() : std::nullopt;
            if (!number || !std::isfinite(*number)) {
                return fail(std::string(name) + " is not a number");
            }
            if (*number < 0.0 || *number > 1.0) {
                return fail(std::string(name) + " is " + numberText(*number) +
                            "; positions are fractions of the playfield, from 0 to 1");
            }
            coordinates[axis] = *number;
        }
        position = Point{coordinates[0], coordinates[1]};
        return true;
    }

    bool parseGame(const Value* game, GameInfo& info)
    {
        if (!game || !game->isMap()) {
            m_errors.push_back("The \"game\" section is missing.");
            return false;
        }
        rejectUnknownKeys(*game, kGameKeys, "game");
        info.title = trimmed(scalarText(game->find("title")).value_or(""));
        if (info.title.empty()) {
            m_errors.push_back("game.title is required.");
        }
        info.platform = trimmed(scalarText(game->find("platform")).value_or(""));
        if (info.platform.empty()) {
            m_errors.push_back("game.platform is required.");
        } else if (!isKnownPlatform(info.platform)) {
            // The entries that need the platform's numbers would fail below; this says why.
            m_errors.push_back("Platform " + inQuotes(info.platform) +
                               " has no direct-switch or flipper-button numbers defined. Add "
                               "them to the wizard's platform table before importing a game "
                               "that uses them.");
        }
        info.rom = trimmed(scalarText(game->find("rom")).value_or(""));
        return m_errors.empty();
    }

    std::vector<SwitchEntry> parseSwitches(const std::vector<const Value*>& items,
                                           const std::string& platform,
                                           std::vector<std::string>& skipped)
    {
        std::vector<SwitchEntry> parsed;
        std::map<int, std::string> seen;
        for (std::size_t index = 0; index < items.size(); ++index) {
            const std::string path = "switches[" + std::to_string(index) + "]";
            const Value& item = *items[index];
            if (!item.isMap()) {
                m_errors.push_back(path + " is not an object.");
                continue;
            }
            rejectUnknownKeys(item, kSwitchKeys, path);
            const std::optional<int> number = requireNumber(item, path);
            const std::optional<std::string> description = requireDescription(item, path);
            if (!number || !description) {
                continue;
            }
            if (const auto it = seen.find(*number); it != seen.end()) {
                m_errors.push_back(path + " (" + inQuotes(*description) +
                                   ") reuses switch number " +
                                   std::to_string(*number) + ", already used by " +
                                   inQuotes(it->second) + ".");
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
                m_errors.push_back(path + " (" + inQuotes(*description) +
                                   ") is marked direct but " +
                                   std::to_string(*number) + " is not a " + platform +
                                   " direct switch number. Expected one of: " + joined(numbers) +
                                   ".");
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
                skipped.push_back(path + " (" + inQuotes(*description) +
                                  "), which ppuc-pinmame does not use");
                continue;
            }
            if (!parsePosition(item, path, *description, entry.position)) {
                continue;
            }
            m_switchPaths[entry.number] = path + " (" + inQuotes(entry.description) + ")";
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
                m_errors.push_back(path + " is not an object.");
                continue;
            }
            rejectUnknownKeys(item, kCoilKeys, path);
            const std::optional<int> number = requireNumber(item, path);
            const std::optional<std::string> description = requireDescription(item, path);
            if (!number || !description) {
                continue;
            }
            const std::string where = path + " (" + inQuotes(*description) + ")";
            if (const auto it = seen.find(*number); it != seen.end()) {
                m_errors.push_back(where + " reuses coil number " + std::to_string(*number) +
                                   ", already used by " + inQuotes(it->second) + ".");
                continue;
            }
            seen.emplace(*number, *description);

            CoilEntry entry;
            entry.number = *number;
            entry.description = *description;
            entry.coilClass = scalarText(item.find("class")).value_or("");
            if (!isKnownCoilClass(entry.coilClass)) {
                m_errors.push_back(where + " has solenoid type " + inQuotes(entry.coilClass) +
                                   ". Expected one of: " + joined(coilClasses()) +
                                   ". This decides the drive power, so it is not guessed.");
                continue;
            }
            const Value* type = item.find("type");
            entry.type = type && !type->isNull() ? scalarText(type).value_or("") : "coil";
            if (!contains(coilTypes(), entry.type)) {
                m_errors.push_back(where + " has device type " + inQuotes(entry.type) +
                                   ". Expected one of: " + joined(coilTypes()) +
                                   ". A flasher is an LED in a stripe, not a PWM output.");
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
                    m_errors.push_back(where + " has a non-numeric fastFlipSwitch.");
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
                        m_errors.push_back(where + " has a non-numeric endSwitches entry.");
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
                m_errors.push_back(path + " is not an object.");
                continue;
            }
            rejectUnknownKeys(item, kFlipperKeys, path);
            const std::string name = trimmed(scalarText(item.find("name")).value_or(""));
            if (name.empty()) {
                m_errors.push_back(path + " has no name.");
                continue;
            }
            const std::string where = path + " (" + inQuotes(name) + ")";
            const std::string position = scalarText(item.find("position")).value_or("");
            const std::optional<int> button = flipperButtonNumber(platform, position);
            if (!button) {
                const std::string positions = joined(flipperPositions(platform));
                m_errors.push_back(where + " has position " + inQuotes(position) + ", which " +
                                   platform + " does not define. Expected one of: " +
                                   (positions.empty() ? "(none)" : positions) + ".");
                continue;
            }
            if (const auto it = seenPosition.find(position); it != seenPosition.end()) {
                m_errors.push_back(where + " reuses position " + inQuotes(position) +
                                   ", already used by " + inQuotes(it->second) + ".");
                continue;
            }
            seenPosition.emplace(position, name);
            const std::optional<int> power = toNumber(item.find("powerCoil"));
            const std::optional<int> hold = toNumber(item.find("holdCoil"));
            if (!power || !hold) {
                m_errors.push_back(where + " needs both powerCoil and holdCoil numbers.");
                continue;
            }
            if (*power == *hold) {
                m_errors.push_back(where + " uses " + std::to_string(*power) +
                                   " for both windings. They are two separate outputs.");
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
                                    const std::string& section)
    {
        std::vector<LedEntry> parsed;
        std::map<int, std::string> seen;
        for (std::size_t index = 0; index < items.size(); ++index) {
            const std::string path = section + "[" + std::to_string(index) + "]";
            const Value& item = *items[index];
            if (!item.isMap()) {
                m_errors.push_back(path + " is not an object.");
                continue;
            }
            rejectUnknownKeys(item, kLedKeys, path);
            const std::optional<int> number = requireNumber(item, path);
            const std::optional<std::string> description = requireDescription(item, path);
            if (!number || !description) {
                continue;
            }
            if (const auto it = seen.find(*number); it != seen.end()) {
                m_errors.push_back(path + " (" + inQuotes(*description) + ") reuses number " +
                                   std::to_string(*number) + ", already used by " +
                                   inQuotes(it->second) + ".");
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
            m_errors.push_back("\"diagrams\" must be an object keyed by " + joined(keys) + ".");
            return parsed;
        }
        rejectUnknownKeys(*diagrams, keys, "diagrams");
        for (const DiagramKind& kind : diagramKinds()) {
            const Value* corners = diagrams->find(kind.key);
            if (!corners) {
                continue;
            }
            std::string error;
            if (std::optional<Corners> read = cornersFromValue(*corners, &error)) {
                parsed.emplace(kind.key, *read);
            } else {
                m_errors.push_back("diagrams." + std::string(kind.key) + " has bad corners: " +
                                   error + ".");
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
            for (const auto& [number, what] :
                 {std::pair{flipper.buttonSwitch, "button"}, std::pair{flipper.eosSwitch,
                                                                       "end-of-stroke"}}) {
                if (const auto it = m_switchPaths.find(number); it != m_switchPaths.end()) {
                    m_errors.push_back(it->second + " has number " + std::to_string(number) +
                                       ", which the tool gives to the " + what +
                                       " switch of flipper " + inQuotes(flipper.name) +
                                       ". Leave flipper switches out of the switch list.");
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
                    m_errors.push_back("Flipper " + inQuotes(flipper.name) + " names " + key + " " +
                                       std::to_string(number) +
                                       ", which is not in the coils section.");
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
            const std::string what =
                "Coil " + std::to_string(coil.number) + " (" + inQuotes(coil.description) + ")";
            if (coil.fastFlipSwitch && !numbers.count(*coil.fastFlipSwitch)) {
                m_errors.push_back(what + " uses switch " + std::to_string(*coil.fastFlipSwitch) +
                                   " for fast flip, which is not in the switches section.");
            }
            for (const int end : coil.endSwitches) {
                if (!numbers.count(end)) {
                    m_errors.push_back(what + " names switch " + std::to_string(end) +
                                       " as an end position, which is not in the switches "
                                       "section.");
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
                m_errors.push_back("Coil " + std::to_string(coil.number) + " (" +
                                   inQuotes(coil.description) +
                                   ") is a flipper winding PinMAME drives as " +
                                   std::to_string(it->second) + ", which " +
                                   inQuotes(taken->second) + " already uses.");
            }
            coil.number = it->second;
        }
    }

    std::vector<std::string> m_errors;
    // Each parsed switch's number to how messages name it.
    std::map<int, std::string> m_switchPaths;
};

} // namespace

ParseResult parseDeviceData(const std::string& json)
{
    return Parser().run(json);
}

} // namespace ppucconfig::wizard
