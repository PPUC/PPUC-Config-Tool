#include "vpx/TableImport.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <system_error>
#include <tuple>

#include "io/Json.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/Lamps.h"
#include "model/Platforms.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

namespace ppucconfig::vpx {

using value::Value;
using wizard::Point;

namespace {

namespace fs = std::filesystem;

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool isIdentifierChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

bool isDigit(char c)
{
    return c >= '0' && c <= '9';
}

// The number after one of the prefixes, when the name is a prefix, digits and maybe a suffix of
// letters and digits that starts with a letter ("l62", "l62a", "sw45"). `suffix` says whether
// there was one.
std::optional<int> numberAfter(const std::string& name, std::initializer_list<const char*> prefixes,
                               bool* suffix = nullptr, bool suffixAllowed = true)
{
    const std::string text = lower(name);
    for (const char* prefix : prefixes) {
        const std::string p = prefix;
        if (text.size() <= p.size() || text.compare(0, p.size(), p) != 0 || !isDigit(text[p.size()])) {
            continue;
        }
        std::size_t end = p.size();
        while (end < text.size() && isDigit(text[end])) {
            ++end;
        }
        if (end - p.size() > 4) {
            continue;
        }
        const bool hasSuffix = end < text.size();
        if (hasSuffix && (!suffixAllowed || !std::isalpha(static_cast<unsigned char>(text[end])))) {
            continue;
        }
        if (hasSuffix && !std::all_of(text.begin() + static_cast<long>(end), text.end(), isIdentifierChar)) {
            continue;
        }
        if (suffix) {
            *suffix = hasSuffix;
        }
        return std::stoi(text.substr(p.size(), end - p.size()));
    }
    return std::nullopt;
}

bool isOneOf(const std::string& type, std::initializer_list<const char*> types)
{
    return std::any_of(types.begin(), types.end(), [&](const char* t) { return type == t; });
}

bool isLightType(const std::string& type)
{
    return isOneOf(type, {"light", "flasher"});
}

bool isSwitchType(const std::string& type)
{
    return isOneOf(type, {"trigger", "kicker", "hittarget", "spinner", "bumper", "gate"});
}

bool isCoilType(const std::string& type)
{
    return isOneOf(type, {"kicker", "gate", "bumper", "flipper", "plunger"});
}

// The script's statements, lower case, comments taken out, continued lines joined, one per
// element: a line split at its colons (outside strings).
std::vector<std::string> statements(const std::string& script)
{
    std::vector<std::string> lines;
    std::string line;
    auto finish = [&] {
        lines.push_back(lower(line));
        line.clear();
    };
    bool inString = false;
    bool inComment = false;
    for (std::size_t i = 0; i < script.size(); ++i) {
        const char c = script[i];
        if (c == '\n' || c == '\r') {
            // "_" at the end of a line continues it.
            std::size_t end = line.size();
            while (end > 0 && (line[end - 1] == ' ' || line[end - 1] == '\t')) {
                --end;
            }
            if (!inString && end > 0 && line[end - 1] == '_' &&
                (end == 1 || line[end - 2] == ' ' || line[end - 2] == '\t')) {
                line.resize(end - 1);
                line += ' ';
                inComment = false;
                continue;
            }
            inString = false;
            inComment = false;
            finish();
            continue;
        }
        if (inComment) {
            continue;
        }
        if (c == '"') {
            inString = !inString;
        } else if (!inString && c == '\'') {
            inComment = true;
            continue;
        } else if (!inString && c == ':') {
            finish();
            continue;
        }
        line += c;
    }
    finish();
    for (std::string& statement : lines) {
        const std::size_t first = statement.find_first_not_of(" \t");
        statement = first == std::string::npos ? std::string() : statement.substr(first);
        while (!statement.empty() && (statement.back() == ' ' || statement.back() == '\t')) {
            statement.pop_back();
        }
    }
    lines.erase(std::remove(lines.begin(), lines.end(), std::string()), lines.end());
    return lines;
}

// The identifiers of a text, strings left out.
std::vector<std::string> identifiers(const std::string& text)
{
    std::vector<std::string> result;
    bool inString = false;
    std::size_t i = 0;
    while (i < text.size()) {
        const char c = text[i];
        if (c == '"') {
            inString = !inString;
            ++i;
            continue;
        }
        if (!inString && (std::isalpha(static_cast<unsigned char>(c)) || c == '_') &&
            (i == 0 || !isIdentifierChar(text[i - 1]))) {
            std::size_t end = i;
            while (end < text.size() && isIdentifierChar(text[end])) {
                ++end;
            }
            result.push_back(text.substr(i, end - i));
            i = end;
            continue;
        }
        ++i;
    }
    return result;
}

// The text after a prefix and blanks, when the statement starts with it.
std::optional<std::string> after(const std::string& statement, const std::string& prefix)
{
    if (statement.compare(0, prefix.size(), prefix) != 0) {
        return std::nullopt;
    }
    std::string rest = statement.substr(prefix.size());
    const std::size_t first = rest.find_first_not_of(" \t");
    return first == std::string::npos ? std::string() : rest.substr(first);
}

// "name(digits)" or "name (digits)" at the start: the number and what follows the ")".
std::optional<std::pair<int, std::string>> indexed(const std::string& text, const std::string& name)
{
    const std::optional<std::string> rest = after(text, name);
    if (!rest || rest->empty() || (*rest)[0] != '(') {
        return std::nullopt;
    }
    std::size_t i = 1;
    while (i < rest->size() && (*rest)[i] == ' ') {
        ++i;
    }
    const std::size_t start = i;
    while (i < rest->size() && isDigit((*rest)[i])) {
        ++i;
    }
    if (i == start) {
        return std::nullopt;
    }
    const int number = std::stoi(rest->substr(start, i - start));
    while (i < rest->size() && (*rest)[i] == ' ') {
        ++i;
    }
    if (i >= rest->size() || (*rest)[i] != ')') {
        return std::nullopt;
    }
    return std::make_pair(number, rest->substr(i + 1));
}

// The value of "= value" at the start of a text.
std::optional<std::string> assigned(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos || text[first] != '=') {
        return std::nullopt;
    }
    const std::size_t value = text.find_first_not_of(" \t", first + 1);
    return value == std::string::npos ? std::string() : text.substr(value);
}

struct Sub {
    std::string name;
    std::string body;
};

std::map<std::string, Sub> subs(const std::vector<std::string>& lines)
{
    std::map<std::string, Sub> result;
    Sub* current = nullptr;
    for (const std::string& line : lines) {
        std::string header = line;
        for (const char* scope : {"private ", "public "}) {
            if (const std::optional<std::string> rest = after(header, scope)) {
                header = *rest;
            }
        }
        if (const std::optional<std::string> rest = after(header, "sub ")) {
            std::size_t end = 0;
            while (end < rest->size() && isIdentifierChar((*rest)[end])) {
                ++end;
            }
            if (end > 0) {
                current = &result[rest->substr(0, end)];
                current->name = rest->substr(0, end);
                continue;
            }
        }
        if (line.rfind("end sub", 0) == 0) {
            current = nullptr;
            continue;
        }
        if (current) {
            current->body += line;
            current->body += '\n';
        }
    }
    return result;
}

// The switch a handler's body closes: Controller.Switch(n) = 1 / True, vpmTimer.PulseSw n.
std::optional<int> switchOf(const std::string& body)
{
    std::size_t at = 0;
    while ((at = body.find("controller.switch", at)) != std::string::npos) {
        const std::string rest = body.substr(at + std::string("controller.").size());
        at += 1;
        if (const auto index = indexed(rest, "switch")) {
            const std::optional<std::string> value = assigned(index->second);
            if (value && (value->rfind("1", 0) == 0 || value->rfind("true", 0) == 0)) {
                return index->first;
            }
        }
    }
    at = 0;
    while ((at = body.find("pulsesw", at)) != std::string::npos) {
        std::size_t i = at + std::string("pulsesw").size();
        at += 1;
        while (i < body.size() && (body[i] == ' ' || body[i] == '(')) {
            ++i;
        }
        const std::size_t start = i;
        while (i < body.size() && isDigit(body[i])) {
            ++i;
        }
        if (i > start) {
            return std::stoi(body.substr(start, i - start));
        }
    }
    return std::nullopt;
}

struct Key {
    DeviceKind kind;
    int number;
    bool operator<(const Key& other) const
    {
        return std::tie(kind, number) < std::tie(other.kind, other.number);
    }
};

Point middle(const std::vector<Point>& points)
{
    Point sum;
    for (const Point& p : points) {
        sum.x += p.x;
        sum.y += p.y;
    }
    const double n = points.empty() ? 1.0 : static_cast<double>(points.size());
    return {sum.x / n, sum.y / n};
}

std::optional<Point> pointOf(const Value* value)
{
    if (!value || !value->isMap()) {
        return std::nullopt;
    }
    const Value* x = value->find("x");
    const Value* y = value->find("y");
    const std::optional<double> px = x ? x->toDouble() : std::nullopt;
    const std::optional<double> py = y ? y->toDouble() : std::nullopt;
    if (!px || !py || !std::isfinite(*px) || !std::isfinite(*py)) {
        return std::nullopt;
    }
    return Point{*px, *py};
}

// Where a part is on the table, in VPX's units: its center or position, else the middle of its
// drag points.
std::optional<Point> tablePointOf(const Value& part)
{
    for (const char* key : {"center", "position"}) {
        if (const std::optional<Point> p = pointOf(part.find(key))) {
            return p;
        }
    }
    const Value* points = part.find("dragpoints");
    if (!points || !points->isList()) {
        return std::nullopt;
    }
    std::vector<Point> all;
    for (const Value& point : points->items()) {
        if (const std::optional<Point> p = pointOf(point.find("center"))) {
            all.push_back(*p);
        }
    }
    if (all.empty()) {
        return std::nullopt;
    }
    return middle(all);
}

std::optional<double> number(const Value& document, const char* key)
{
    const Value* value = document.find(key);
    return value ? value->toDouble() : std::nullopt;
}

} // namespace

const char* kindKey(DeviceKind kind)
{
    switch (kind) {
    case DeviceKind::Switch:
        return "switches";
    case DeviceKind::Lamp:
        return "lamps";
    case DeviceKind::Flasher:
        return "flashers";
    case DeviceKind::Coil:
        return "coils";
    }
    return "";
}

std::vector<TableDevice>
findDevices(const std::vector<ScriptedPart>& parts, const std::string& script,
            const std::vector<std::pair<std::string, std::vector<std::string>>>& collections)
{
    std::map<std::string, const ScriptedPart*> byName;
    for (const ScriptedPart& part : parts) {
        byName[lower(part.part.name)] = &part;
    }
    auto partNamed = [&](const std::string& name) -> const ScriptedPart* {
        const auto it = byName.find(name);
        return it == byName.end() ? nullptr : it->second;
    };
    // A part an identifier names: itself, or one of its events ("flasherflash3_timer").
    auto partOf = [&](const std::string& identifier) -> const ScriptedPart* {
        if (const ScriptedPart* part = partNamed(identifier)) {
            return part;
        }
        const std::size_t underscore = identifier.rfind('_');
        return underscore == std::string::npos ? nullptr : partNamed(identifier.substr(0, underscore));
    };

    std::map<Key, std::vector<const ScriptedPart*>> scripted;
    std::set<std::string> taken;
    auto assign = [&](DeviceKind kind, int number, const ScriptedPart* part) {
        if (!part || number <= 0) {
            return;
        }
        std::vector<const ScriptedPart*>& list = scripted[{kind, number}];
        if (std::find(list.begin(), list.end(), part) == list.end()) {
            list.push_back(part);
        }
        taken.insert(lower(part->part.name));
    };

    const std::vector<std::string> lines = statements(script);
    const std::map<std::string, Sub> allSubs = subs(lines);

    // Lamps.
    std::vector<std::string> mapped;
    for (const std::string& line : lines) {
        std::string text = line;
        if (const std::optional<std::string> rest = after(text, "set ")) {
            text = *rest;
        }
        if (const auto index = indexed(text, "lights")) {
            if (const std::optional<std::string> value = assigned(index->second)) {
                for (const std::string& name : identifiers(*value)) {
                    if (const ScriptedPart* part = partNamed(name); part && isLightType(part->part.type)) {
                        assign(DeviceKind::Lamp, index->first, part);
                    }
                }
            }
            continue;
        }
        if (const std::optional<std::string> rest = after(text, "lampz.massassign")) {
            const std::size_t comma = rest->find(',');
            const std::string first = rest->substr(0, comma);
            if (comma != std::string::npos && !first.empty() &&
                std::all_of(first.begin(), first.end(), [](char c) { return isDigit(c) || c == ' '; })) {
                const int lamp = std::stoi(first);
                for (const std::string& name : identifiers(rest->substr(comma + 1))) {
                    if (const ScriptedPart* part = partNamed(name); part && isLightType(part->part.type)) {
                        assign(DeviceKind::Lamp, lamp, part);
                    }
                }
            }
            continue;
        }
        if (const std::optional<std::string> rest = after(text, "vpmmaplights")) {
            const std::vector<std::string> names = identifiers(*rest);
            if (!names.empty()) {
                mapped.push_back(names.front());
            }
        }
    }
    // vpmMapLights: a light of the collection lights the lamp of its timer interval.
    for (const std::string& collection : mapped) {
        for (const auto& [name, members] : collections) {
            if (name != collection) {
                continue;
            }
            for (const std::string& member : members) {
                const ScriptedPart* part = partNamed(lower(member));
                if (part && isLightType(part->part.type) && part->timerInterval > 0 &&
                    !taken.count(lower(member))) {
                    assign(DeviceKind::Lamp, part->timerInterval, part);
                }
            }
        }
    }

    // Switches: the handlers of the parts.
    for (const auto& [name, sub] : allSubs) {
        const std::size_t underscore = name.rfind('_');
        if (underscore == std::string::npos) {
            continue;
        }
        const std::string event = name.substr(underscore + 1);
        if (!isOneOf(event, {"hit", "slingshot", "spin", "dropped"})) {
            continue;
        }
        const ScriptedPart* part = partNamed(name.substr(0, underscore));
        if (!part) {
            continue;
        }
        if (const std::optional<int> number = switchOf(sub.body)) {
            assign(DeviceKind::Switch, *number, part);
        }
    }

    // Flashers and coils: the solenoids' callbacks.
    for (const std::string& line : lines) {
        std::optional<std::pair<int, std::string>> index = indexed(line, "solcallback");
        if (!index) {
            index = indexed(line, "solmodcallback");
        }
        const std::optional<std::string> value = index ? assigned(index->second) : std::nullopt;
        if (!value || value->size() < 2 || (*value)[0] != '"') {
            continue;
        }
        const std::size_t close = value->find('"', 1);
        const std::string callback = value->substr(1, close == std::string::npos ? std::string::npos : close - 1);
        const int solenoid = index->first;
        std::vector<const ScriptedPart*> referenced;
        auto refer = [&](const ScriptedPart* part) {
            if (part && std::find(referenced.begin(), referenced.end(), part) == referenced.end()) {
                referenced.push_back(part);
            }
        };
        const std::vector<std::string> names = identifiers(callback);
        if (!names.empty()) {
            if (const ScriptedPart* part = partNamed(names.front())) {
                // "Kicker.SolOut", "Gate.Open"
                refer(part);
            } else if (const auto sub = allSubs.find(names.front()); sub != allSubs.end()) {
                for (const std::string& identifier : identifiers(sub->second.body)) {
                    refer(partOf(identifier));
                }
            }
            for (std::size_t i = 1; i < names.size(); ++i) {
                refer(partNamed(names[i]));
            }
        }
        bool lights = false;
        for (const ScriptedPart* part : referenced) {
            lights = lights || isLightType(part->part.type);
        }
        for (const ScriptedPart* part : referenced) {
            if (lights ? isLightType(part->part.type) : part->part.type == "primitive") {
                assign(DeviceKind::Flasher, solenoid, part);
            }
            if (isCoilType(part->part.type)) {
                assign(DeviceKind::Coil, solenoid, part);
            }
        }
    }

    // The names of the parts the script did not take.
    struct Named {
        const ScriptedPart* part;
        bool suffix;
    };
    std::map<Key, std::vector<Named>> named;
    for (const ScriptedPart& part : parts) {
        const std::string& type = part.part.type;
        const std::string name = lower(part.part.name);
        if (taken.count(name)) {
            continue;
        }
        bool suffix = false;
        if (isLightType(type)) {
            if (const auto n = numberAfter(name, {"flasher", "f"}, &suffix)) {
                named[{DeviceKind::Flasher, *n}].push_back({&part, suffix});
            } else if (const auto n = numberAfter(name, {"light", "lamp", "l"}, &suffix)) {
                named[{DeviceKind::Lamp, *n}].push_back({&part, suffix});
            }
        }
        if (isSwitchType(type)) {
            if (const auto n = numberAfter(name, {"switch", "sw", "s"}, &suffix)) {
                named[{DeviceKind::Switch, *n}].push_back({&part, suffix});
            }
        }
        if (isCoilType(type)) {
            if (const auto n = numberAfter(name, {"solenoid", "coil", "sol"}, &suffix, false)) {
                named[{DeviceKind::Coil, *n}].push_back({&part, suffix});
            }
        }
    }

    // The callbacks' names as the script spells them: "SolTrough", not "soltrough".
    std::map<int, std::string> callbacks;
    {
        std::size_t start = 0;
        while (start < script.size()) {
            std::size_t end = script.find('\n', start);
            if (end == std::string::npos) {
                end = script.size();
            }
            const std::string line = script.substr(start, end - start);
            const std::string low = lower(line);
            for (const char* key : {"solcallback(", "solmodcallback("}) {
                const std::size_t at = low.find(key);
                if (at == std::string::npos) {
                    continue;
                }
                const std::size_t open = at + std::string(key).size();
                const std::size_t close = low.find(')', open);
                const std::size_t quote = low.find('"', close == std::string::npos ? open : close);
                if (close == std::string::npos || quote == std::string::npos) {
                    continue;
                }
                const std::string digits = low.substr(open, close - open);
                if (digits.empty() || !std::all_of(digits.begin(), digits.end(), [](char c) { return isDigit(c); })) {
                    continue;
                }
                std::size_t stop = quote + 1;
                while (stop < line.size() && (std::isalnum(static_cast<unsigned char>(line[stop])) || line[stop] == '_')) {
                    ++stop;
                }
                if (stop > quote + 1) {
                    callbacks.emplace(std::stoi(digits), line.substr(quote + 1, stop - quote - 1));
                }
            }
            start = end + 1;
        }
    }
    std::vector<TableDevice> devices;
    for (const auto& [key, list] : scripted) {
        TableDevice device{key.kind, key.number, {}, {}, true};
        std::vector<Point> points;
        for (const ScriptedPart* part : list) {
            device.parts.push_back(part->part.name);
            device.partTypes.push_back(part->part.type);
            points.push_back(part->part.position);
        }
        device.position = middle(points);
        const auto callback = callbacks.find(key.number);
        device.name = (key.kind == DeviceKind::Coil || key.kind == DeviceKind::Flasher) && callback != callbacks.end()
                          ? callback->second
                          : device.parts.empty() ? std::string() : device.parts.front();
        devices.push_back(std::move(device));
    }
    for (const auto& [key, list] : named) {
        if (scripted.count(key)) {
            continue;
        }
        const bool plain = std::any_of(list.begin(), list.end(), [](const Named& n) { return !n.suffix; });
        TableDevice device{key.kind, key.number, {}, {}, false};
        std::vector<Point> points;
        for (const Named& n : list) {
            if (plain && n.suffix) {
                continue;
            }
            device.parts.push_back(n.part->part.name);
            device.partTypes.push_back(n.part->part.type);
            points.push_back(n.part->part.position);
        }
        device.position = middle(points);
        device.name = device.parts.empty() ? std::string() : device.parts.front();
        devices.push_back(std::move(device));
    }
    std::sort(devices.begin(), devices.end(), [](const TableDevice& a, const TableDevice& b) {
        return std::tie(a.kind, a.number) < std::tie(b.kind, b.number);
    });
    return devices;
}

std::optional<UnpackedTable> readUnpackedTable(const fs::path& folder, text::Message* error)
{
    auto fail = [&](text::Message message) -> std::optional<UnpackedTable> {
        if (error) {
            *error = std::move(message);
        }
        return std::nullopt;
    };
    const std::optional<std::string> tableText = io::readTextFile(folder / "table.json");
    if (!tableText) {
        return fail(text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "%1 has no table.json: it is no table VPX "
                                                    "unpacked"),
                                  io::utf8FromPath(folder)));
    }
    const io::YamlParseResult tableJson = io::parseJson(*tableText);
    if (!tableJson.error.empty() || !tableJson.document.isMap()) {
        return fail(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "table.json cannot be read: %1"),
                                  tableJson.error));
    }
    UnpackedTable table;
    const Value& document = tableJson.document;
    table.left = number(document, "left").value_or(0);
    table.top = number(document, "top").value_or(0);
    table.right = number(document, "right").value_or(0);
    table.bottom = number(document, "bottom").value_or(0);
    const double width = table.right - table.left;
    const double height = table.bottom - table.top;
    if (!(width > 0) || !(height > 0)) {
        return fail(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core", "the table has no playfield bounds in table.json")));
    }
    table.imageName = model::textField(document, "image");

    // The picture: images/<name>.<extension>, its description <name>.json beside it.
    std::error_code ec;
    if (!table.imageName.empty()) {
        for (const fs::directory_entry& entry : fs::directory_iterator(folder / "images", ec)) {
            const fs::path& path = entry.path();
            if (lower(path.extension().string()) != ".json" &&
                lower(io::utf8FromPath(path.stem())) == lower(table.imageName)) {
                table.image = path;
                break;
            }
        }
    }

    std::vector<ScriptedPart> parts;
    std::vector<fs::path> files;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder / "parts", ec)) {
        if (lower(entry.path().extension().string()) == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
        const std::optional<std::string> text = io::readTextFile(file);
        if (!text) {
            continue;
        }
        const io::YamlParseResult part = io::parseJson(*text);
        if (!part.error.empty() || !part.document.isMap()) {
            continue;
        }
        const std::string type = model::textField(part.document, "$type");
        // Walls and rubbers are switches only through a handler in the script (a standup target
        // made of a wall, a slingshot).
        if (!isLightType(type) && !isSwitchType(type) && !isCoilType(type) &&
            !isOneOf(type, {"primitive", "surface", "rubber"})) {
            continue;
        }
        // A light of the backdrop is on the backglass, not on the playfield.
        if (const Value* backdrop = part.document.find("desktop_backdrop");
            backdrop && backdrop->toBool().value_or(false)) {
            continue;
        }
        const std::optional<Point> at = tablePointOf(part.document);
        if (!at) {
            continue;
        }
        const Point position{(at->x - table.left) / width, (table.bottom - at->y) / height};
        // A little past the edge is on it: a part at the rail.
        if (position.x < -0.02 || position.x > 1.02 || position.y < -0.02 || position.y > 1.02) {
            continue;
        }
        if (type == "kicker") {
            // Every kicker is a hole the ball falls into: a saucer, a scoop, a popper behind a
            // wall (a kicker on another surface), the outhole (the drain) and the trough's. Not
            // an autoplunger in the shooter lane, which kicks a ball lying on the playfield.
            const std::string name = lower(io::utf8FromPath(file.stem()));
            const bool plunger = name.find("autokick") != std::string::npos ||
                                 name.find("plunger") != std::string::npos;
            const std::optional<Point> centre = pointOf(part.document.find("center"));
            const std::optional<double> radius = number(part.document, "radius");
            const Point at = centre ? Point{(centre->x - table.left) / width, (table.bottom - centre->y) / height}
                                    : Point{-1, -1};
            if (!plunger && centre && radius && *radius > 0 && at.x >= 0 && at.x <= 1 && at.y >= 0 &&
                at.y <= 1) {
                table.holes.push_back({{(centre->x - table.left) / width, (table.bottom - centre->y) / height},
                                       *radius / width});
            }
        }
        if (type == "light") {
            // An insert: a light under the playfield picture, its outline its drag points.
            const std::string image = lower(model::textField(part.document, "image"));
            const std::string layer = lower(model::textField(part.document, "named_layer")) + " " +
                                      lower(model::textField(part.document, "part_group"));
            const Value* points = part.document.find("dragpoints");
            if (((!table.imageName.empty() && image == lower(table.imageName)) ||
                 layer.find("insert") != std::string::npos) &&
                points && points->isList() && points->items().size() >= 3) {
                std::vector<Point> outline;
                for (const Value& point : points->items()) {
                    if (const std::optional<Point> p = pointOf(point.find("center"))) {
                        outline.push_back({(p->x - table.left) / width, (table.bottom - p->y) / height});
                    }
                }
                if (outline.size() >= 3) {
                    table.inserts.push_back(std::move(outline));
                }
            }
        }
        ScriptedPart scripted;
        scripted.part.name = io::utf8FromPath(file.stem());
        scripted.part.type = type;
        scripted.part.position = {std::clamp(position.x, 0.0, 1.0), std::clamp(position.y, 0.0, 1.0)};
        scripted.timerInterval = static_cast<int>(model::intField(part.document, "timer_interval", 0));
        scripted.radius = number(part.document, "radius").value_or(0);
        parts.push_back(std::move(scripted));
    }

    std::vector<std::pair<std::string, std::vector<std::string>>> collections;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder / "collections", ec)) {
        if (lower(entry.path().extension().string()) != ".json") {
            continue;
        }
        const std::optional<std::string> text = io::readTextFile(entry.path());
        const io::YamlParseResult collection = text ? io::parseJson(*text) : io::YamlParseResult{};
        const Value* members = collection.document.isMap() ? collection.document.find("parts") : nullptr;
        std::vector<std::string> names;
        for (const Value& member : members && members->isList() ? members->items() : std::vector<Value>()) {
            names.push_back(member.text());
        }
        collections.emplace_back(lower(io::utf8FromPath(entry.path().stem())), std::move(names));
    }

    const std::string script = io::readTextFile(folder / "script.vbs").value_or(std::string());
    table.devices = findDevices(parts, script, collections);
    table.gi = findGi(parts, script, collections);

    std::set<std::string> used;
    for (const TableDevice& device : table.devices) {
        used.insert(device.parts.begin(), device.parts.end());
    }
    for (const ScriptedPart& part : parts) {
        table.parts.push_back(part.part);
        if (part.part.type == "light" && !used.count(part.part.name)) {
            table.unassignedLights.push_back(part.part.name);
        }
    }
    return table;
}

std::optional<DeviceKind> deviceKind(const model::Component& component)
{
    using model::ComponentKind;
    const std::string type = model::textField(component.fields, "type");
    const std::string role = model::textField(component.fields, "ledRole");
    switch (component.kind) {
    case ComponentKind::Switch:
    case ComponentKind::MatrixSwitch:
        return DeviceKind::Switch;
    case ComponentKind::MatrixLamp:
        return DeviceKind::Lamp;
    case ComponentKind::Led:
        if (role.empty() || role == "lamp") {
            return DeviceKind::Lamp;
        }
        if (role == "flasher") {
            return DeviceKind::Flasher;
        }
        return std::nullopt;
    case ComponentKind::Output:
        if (type == "lamp") {
            return DeviceKind::Lamp;
        }
        if (type == "flasher") {
            return DeviceKind::Flasher;
        }
        if (type == "gi") {
            return std::nullopt;
        }
        return DeviceKind::Coil;
    default:
        return std::nullopt;
    }
}

namespace {

std::optional<Point> currentPosition(const model::Component& component)
{
    return pointOf(component.fields.find("playfield"));
}

// A table's script has PinMAME's numbers, 0 and below for the cabinet (sam.vbs).
int runtimeNumber(const TableDevice& device)
{
    return device.kind == DeviceKind::Switch
               ? static_cast<int>(model::busSwitchNumber(device.number))
               : device.number;
}

} // namespace

std::vector<Placement> placements(const model::Game& game, const UnpackedTable& table)
{
    std::map<Key, const TableDevice*> devices;
    for (const TableDevice& device : table.devices) {
        devices[{device.kind, runtimeNumber(device)}] = &device;
    }
    std::vector<Placement> result;
    for (const model::Component& component : game.components()) {
        const std::optional<DeviceKind> kind = deviceKind(component);
        if (!kind || (!component.fields.find("number") && !model::mixesLamps(component.fields))) {
            continue;
        }
        const int number = static_cast<int>(model::runtimeNumber(component));
        const auto it = devices.find({*kind, number});
        if (it == devices.end()) {
            continue;
        }
        Placement placement;
        placement.kind = *kind;
        placement.number = number;
        placement.componentId = component.id;
        placement.current = currentPosition(component);
        placement.position = it->second->position;
        placement.parts = it->second->parts;
        placement.fromScript = it->second->fromScript;
        result.push_back(std::move(placement));
    }
    return result;
}

std::vector<TableDevice> unmatched(const model::Game& game, const UnpackedTable& table)
{
    std::set<Key> known;
    for (const model::Component& component : game.components()) {
        if (const std::optional<DeviceKind> kind = deviceKind(component)) {
            known.insert({*kind, static_cast<int>(model::runtimeNumber(component))});
            // Every lamp of an LED that mixes three has its device.
            for (const int64_t lamp : model::lampsOf(component)) {
                known.insert({*kind, static_cast<int>(lamp)});
            }
        }
    }
    std::vector<TableDevice> result;
    for (const TableDevice& device : table.devices) {
        if (!known.count({device.kind, runtimeNumber(device)})) {
            result.push_back(device);
        }
    }
    return result;
}

double distance(Point a, Point b)
{
    const double dx = a.x - b.x;
    const double dy = (a.y - b.y) * 2.2;
    return std::sqrt(dx * dx + dy * dy);
}

std::string undersidePicture(const std::string& playfieldPicture)
{
    if (playfieldPicture == runtime::kPlayfieldPicture) {
        return std::string(kUndersideFolder) + "playfield.png";
    }
    if (!isPlayfieldPicture(playfieldPicture)) {
        return {};
    }
    const std::string prefix = runtime::kVariantFilesFolder;
    const std::size_t slash = playfieldPicture.find('/', prefix.size());
    return std::string(kUndersideFolder) + playfieldPicture.substr(prefix.size(), slash - prefix.size()) +
           ".png";
}

bool isPlayfieldPicture(const std::string& path)
{
    if (path == runtime::kPlayfieldPicture) {
        return true;
    }
    const std::string prefix = runtime::kVariantFilesFolder;
    if (path.rfind(prefix, 0) != 0) {
        return false;
    }
    const std::size_t slash = path.find('/', prefix.size());
    return slash != std::string::npos && path.substr(slash + 1) == runtime::kPlayfieldPicture;
}

namespace {

// A script's statements, lower case, without comments: a line split at its colons.
std::vector<std::string> statementsOf(const std::string& script)
{
    std::vector<std::string> statements;
    std::size_t start = 0;
    while (start <= script.size()) {
        std::size_t end = script.find('\n', start);
        if (end == std::string::npos) {
            end = script.size();
        }
        std::string line = lower(script.substr(start, end - start));
        // A comment from its apostrophe on, outside a string.
        bool quoted = false;
        for (std::size_t i = 0; i < line.size(); ++i) {
            if (line[i] == '"') {
                quoted = !quoted;
            } else if (line[i] == '\'' && !quoted) {
                line.resize(i);
                break;
            }
        }
        std::size_t from = 0;
        quoted = false;
        for (std::size_t i = 0; i <= line.size(); ++i) {
            if (i < line.size() && line[i] == '"') {
                quoted = !quoted;
            }
            if (i == line.size() || (line[i] == ':' && !quoted)) {
                std::string statement = line.substr(from, i - from);
                const std::size_t first = statement.find_first_not_of(" \t\r");
                if (first != std::string::npos) {
                    const std::size_t last = statement.find_last_not_of(" \t\r");
                    statements.push_back(statement.substr(first, last - first + 1));
                }
                from = i + 1;
            }
        }
        start = end + 1;
    }
    return statements;
}

bool hasWord(const std::string& text, const std::string& word)
{
    for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
        const bool before = at == 0 || !(std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == '_');
        const std::size_t after = at + word.size();
        const bool behind = after >= text.size() ||
                            !(std::isalnum(static_cast<unsigned char>(text[after])) || text[after] == '_');
        if (before && behind) {
            return true;
        }
    }
    return false;
}

} // namespace

std::vector<std::pair<std::string, int>> giStringsOfScript(const std::string& script,
                                                           const std::vector<std::string>& collections)
{
    std::vector<std::pair<std::string, int>> found;
    auto known = [&found](const std::string& name) {
        return std::any_of(found.begin(), found.end(), [&name](const auto& f) { return f.first == name; });
    };
    // The case of each Select being read, innermost last; nothing in a case not a GI number.
    std::vector<std::optional<int>> cases;
    for (const std::string& statement : statementsOf(script)) {
        if (statement.rfind("select case", 0) == 0) {
            cases.emplace_back();
            continue;
        }
        if (statement.rfind("end select", 0) == 0) {
            if (!cases.empty()) {
                cases.pop_back();
            }
            continue;
        }
        if (cases.empty()) {
            continue;
        }
        if (statement.rfind("case ", 0) == 0) {
            // "Case 4": a GI number, 0 to 7; "Case Else", "Case 1, 2", a name: none.
            const std::string rest = statement.substr(5);
            const bool digits = !rest.empty() && rest.size() <= 1 &&
                                std::all_of(rest.begin(), rest.end(), [](unsigned char c) { return std::isdigit(c); });
            cases.back() = digits ? std::optional<int>(rest[0] - '0') : std::nullopt;
            continue;
        }
        if (!cases.back()) {
            continue;
        }
        for (const std::string& collection : collections) {
            if (!known(collection) && hasWord(statement, collection)) {
                found.emplace_back(collection, *cases.back());
            }
        }
    }
    return found;
}

std::vector<GiGroup> findGi(const std::vector<ScriptedPart>& parts, const std::string& script,
                            const std::vector<std::pair<std::string, std::vector<std::string>>>& collections)
{
    std::map<std::string, const ScriptedPart*> lights;
    for (const ScriptedPart& part : parts) {
        if (part.part.type == "light") {
            lights[lower(part.part.name)] = &part;
        }
    }
    // The collections of lights, and which of them the script switches with a GI number.
    std::vector<std::string> names;
    for (const auto& [name, members] : collections) {
        if (std::any_of(members.begin(), members.end(),
                        [&lights](const std::string& m) { return lights.count(lower(m)) > 0; })) {
            names.push_back(name);
        }
    }
    const std::vector<std::pair<std::string, int>> numbers = giStringsOfScript(script, names);
    auto numberOf = [&numbers](const std::string& name) -> std::optional<int> {
        for (const auto& [collection, wpc] : numbers) {
            if (collection == name) {
                return wpc;
            }
        }
        return std::nullopt;
    };

    std::vector<GiGroup> groups;
    std::set<std::string> taken;
    auto addBulbs = [&](GiGroup& group, const std::vector<std::string>& members) {
        for (const std::string& member : members) {
            const auto it = lights.find(lower(member));
            if (it == lights.end() || !taken.insert(it->first).second) {
                continue;
            }
            const ScriptedPart& light = *it->second;
            const bool effect = light.radius >= 300;
            // A bulb's other lights at its place: its glow, its reflection.
            GiBulb* same = nullptr;
            for (GiBulb& bulb : group.bulbs) {
                if (distance(bulb.position, light.part.position) < 0.016) {
                    same = &bulb;
                    break;
                }
            }
            if (same) {
                const double n = static_cast<double>(same->parts.size());
                same->position = {(same->position.x * n + light.part.position.x) / (n + 1),
                                  (same->position.y * n + light.part.position.y) / (n + 1)};
                same->parts.push_back(light.part.name);
                same->effect = same->effect && effect;
            } else {
                group.bulbs.push_back({{light.part.name}, light.part.position, effect});
            }
        }
    };
    for (const auto& [name, members] : collections) {
        const std::optional<int> wpc = numberOf(name);
        if (!wpc && name.find("gi") == std::string::npos) {
            continue;
        }
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            continue;
        }
        GiGroup group;
        group.wpc = wpc;
        // The name as the table spells it: the collection's file is lower case here.
        group.name = name;
        addBulbs(group, members);
        if (!group.bulbs.empty()) {
            groups.push_back(std::move(group));
        }
    }
    // The gi lights in no GI collection.
    std::vector<std::string> loose;
    for (const auto& [name, light] : lights) {
        if (!taken.count(name) && name.size() > 2 && name.compare(0, 2, "gi") == 0 &&
            std::isdigit(static_cast<unsigned char>(name[2]))) {
            loose.push_back(light->part.name);
        }
    }
    if (!loose.empty()) {
        GiGroup group;
        addBulbs(group, loose);
        groups.push_back(std::move(group));
    }
    // Numbered strings first, by their number.
    std::stable_sort(groups.begin(), groups.end(), [](const GiGroup& a, const GiGroup& b) {
        return a.wpc.value_or(99) < b.wpc.value_or(99);
    });
    return groups;
}

std::vector<GiPlacement> giPlacements(const model::Game& game, int number,
                                      const std::vector<wizard::Point>& bulbs)
{
    std::vector<const model::Component*> leds;
    for (const model::Component& component : game.components()) {
        if (component.kind == model::ComponentKind::Led &&
            model::textField(component.fields, "ledRole") == "gi" &&
            model::intField(component.fields, "number", -1) == number) {
            leds.push_back(&component);
        }
    }
    // By their string, then their place on it.
    std::stable_sort(leds.begin(), leds.end(), [](const model::Component* a, const model::Component* b) {
        const std::string sa = model::textField(a->fields, "string");
        const std::string sb = model::textField(b->fields, "string");
        return sa != sb ? sa < sb
                        : model::intField(a->fields, "ledNumber") < model::intField(b->fields, "ledNumber");
    });
    std::vector<GiPlacement> result;
    std::vector<bool> used(bulbs.size(), false);
    std::vector<bool> done(leds.size(), false);
    // The LEDs placed already keep to their bulbs: the nearest pairs first.
    struct Pair {
        double distance;
        std::size_t led;
        std::size_t bulb;
    };
    std::vector<Pair> pairs;
    for (std::size_t l = 0; l < leds.size(); ++l) {
        if (const std::optional<Point> current = currentPosition(*leds[l])) {
            for (std::size_t b = 0; b < bulbs.size(); ++b) {
                pairs.push_back({distance(*current, bulbs[b]), l, b});
            }
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.distance < b.distance; });
    for (const Pair& pair : pairs) {
        if (done[pair.led] || used[pair.bulb]) {
            continue;
        }
        done[pair.led] = true;
        used[pair.bulb] = true;
        result.push_back({leds[pair.led]->id, pair.bulb, bulbs[pair.bulb], currentPosition(*leds[pair.led])});
    }
    std::size_t next = 0;
    for (std::size_t l = 0; l < leds.size(); ++l) {
        if (done[l]) {
            continue;
        }
        while (next < bulbs.size() && used[next]) {
            ++next;
        }
        if (next >= bulbs.size()) {
            break;
        }
        used[next] = true;
        result.push_back({leds[l]->id, next, bulbs[next], std::nullopt});
    }
    std::sort(result.begin(), result.end(),
              [](const GiPlacement& a, const GiPlacement& b) { return a.bulb < b.bulb; });
    return result;
}

std::string deviceDescription(const TableDevice& device)
{
    std::string name = device.name.empty() && !device.parts.empty() ? device.parts.front() : device.name;
    // The prefix that says what it is, and the number: "SolTrough", "sw15", "Light62a".
    for (const char* prefix : {"solenoid", "sol", "coil", "switch", "sw", "flasher", "light", "lamp", "s", "l", "f"}) {
        const std::string p = prefix;
        if (name.size() < p.size() || lower(name.substr(0, p.size())) != p) {
            continue;
        }
        const char next = name.size() > p.size() ? name[p.size()] : '\0';
        if (next == '\0' || isDigit(next) || next == '_' || std::isupper(static_cast<unsigned char>(next))) {
            name = name.substr(p.size());
            break;
        }
    }
    // Its words: split at underscores, spaces, digits and where a capital starts a word.
    std::vector<std::string> words;
    std::string word;
    auto flush = [&] {
        // A suffix of one small letter ("15a") is no word.
        if (!word.empty() && !(word.size() == 1 && std::islower(static_cast<unsigned char>(word[0])))) {
            words.push_back(word);
        }
        word.clear();
    };
    for (std::size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        if (c == '_' || c == ' ' || c == '-' || isDigit(c)) {
            flush();
            continue;
        }
        const bool upper = std::isupper(static_cast<unsigned char>(c)) != 0;
        const bool nextLower = i + 1 < name.size() && std::islower(static_cast<unsigned char>(name[i + 1])) != 0;
        const bool prevLower = !word.empty() && std::islower(static_cast<unsigned char>(word.back())) != 0;
        const bool prevUpper = !word.empty() && std::isupper(static_cast<unsigned char>(word.back())) != 0;
        // "LeftSling" -> Left, Sling; "VUKKicker" -> VUK, Kicker.
        if (upper && (prevLower || (prevUpper && nextLower))) {
            flush();
        }
        word += c;
    }
    flush();
    std::string description;
    for (std::string& w : words) {
        w[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(w[0])));
        description += (description.empty() ? "" : " ") + w;
    }
    if (!description.empty()) {
        return description;
    }
    if (device.kind == DeviceKind::Coil) {
        for (const std::string& type : device.partTypes) {
            if (type == "flipper") {
                return "Flipper";
            }
            if (type == "bumper") {
                return "Jet Bumper";
            }
            if (type == "kicker") {
                return "Kicker";
            }
            if (type == "plunger") {
                return "Plunger";
            }
            if (type == "gate") {
                return "Gate";
            }
        }
    }
    const char* kind = device.kind == DeviceKind::Switch    ? "Switch"
                       : device.kind == DeviceKind::Lamp    ? "Lamp"
                       : device.kind == DeviceKind::Flasher ? "Flasher"
                                                            : "Coil";
    return std::string(kind) + " " + std::to_string(device.number);
}

std::vector<NewDevice> newDevices(const model::Game& game, const UnpackedTable& table)
{
    using model::ComponentKind;
    const std::vector<const model::Component*> switchMatrices = game.ofKind(ComponentKind::SwitchMatrix);
    const std::vector<const model::Component*> lampMatrices = game.ofKind(ComponentKind::LampMatrix);
    std::vector<NewDevice> result;
    for (const TableDevice& device : unmatched(game, table)) {
        NewDevice created;
        created.device = device;
        created.description = deviceDescription(device);
        switch (device.kind) {
        case DeviceKind::Switch:
            if (!switchMatrices.empty()) {
                created.component = ComponentKind::MatrixSwitch;
                created.parentId = switchMatrices.front()->id;
            } else {
                created.component = ComponentKind::Switch;
            }
            break;
        case DeviceKind::Lamp:
            if (!lampMatrices.empty()) {
                created.component = ComponentKind::MatrixLamp;
                created.parentId = lampMatrices.front()->id;
            } else {
                created.component = ComponentKind::Output;
                created.type = "lamp";
            }
            break;
        case DeviceKind::Flasher:
            created.component = ComponentKind::Output;
            created.type = "flasher";
            break;
        case DeviceKind::Coil: {
            created.component = ComponentKind::Output;
            std::string names = lower(device.name);
            for (const std::string& part : device.parts) {
                names += " " + lower(part);
            }
            created.type = names.find("motor") != std::string::npos    ? "motor"
                           : names.find("shaker") != std::string::npos ? "shaker"
                                                                       : "coil";
            break;
        }
        }
        result.push_back(std::move(created));
    }
    return result;
}

edit::Command createDevices(const model::Game& game, const std::vector<NewDevice>& devices,
                            std::vector<std::string>* ids)
{
    // Each step made from the game as the ones before leave it.
    model::Game scratch = game;
    std::vector<edit::Command> commands;
    for (const NewDevice& created : devices) {
        std::string id;
        edit::Command add = edit::addComponent(scratch, created.component, created.parentId, &id);
        edit::applyChanges(scratch, add, false);
        commands.push_back(std::move(add));
        std::vector<std::pair<std::string, std::optional<Value>>> fields = {
            {"description", Value::string(created.description)},
            {"number", Value::integer(created.device.number)},
            {"playfield", wizard::positionToValue(created.device.position)},
        };
        if (created.parentId.empty()) {
            // On no board yet: the user chooses where it is wired.
            fields.emplace_back("board", std::nullopt);
            fields.emplace_back("port", std::nullopt);
        }
        if (created.component == model::ComponentKind::Output) {
            fields.emplace_back("type", Value::plain(created.type));
            // No guessed bound: validation asks for the coil's own.
            fields.emplace_back("maxPulseTime", Value::integer(0));
        }
        edit::Command set = edit::setFields(scratch, id, fields);
        edit::applyChanges(scratch, set, false);
        commands.push_back(std::move(set));
        if (ids) {
            ids->push_back(id);
        }
    }
    if (commands.empty()) {
        return {};
    }
    return edit::combine(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "Create devices from a VPX table")),
                         std::move(commands));
}

} // namespace ppucconfig::vpx
