#include "bus/BusProtocol.h"

#include <charconv>
#include <cstdio>

#include "io/Json.h"

namespace ppucconfig::bus {

using value::Value;

namespace {

std::string textOf(const Value& object, std::string_view key)
{
    const Value* v = object.find(key);
    return v && v->isScalar() ? v->text() : std::string();
}

int64_t integerOf(const Value& object, std::string_view key, int64_t fallback)
{
    const Value* v = object.find(key);
    if (!v) {
        return fallback;
    }
    return v->toInteger().value_or(fallback);
}

bool flagOf(const Value& object, std::string_view key)
{
    const Value* v = object.find(key);
    return v && v->toBool().value_or(false);
}

std::string jsonString(std::string_view text)
{
    std::string out = "\"";
    for (const char c : text) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buffer[8];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                out += buffer;
            } else {
                out += c;
            }
        }
    }
    return out + "\"";
}

BenchDevice device(const Value& object)
{
    BenchDevice d;
    d.number = static_cast<int>(integerOf(object, "number", 0));
    d.board = static_cast<int>(integerOf(object, "board", 0));
    d.port = static_cast<int>(integerOf(object, "port", 0));
    d.description = textOf(object, "description");
    d.pulseMs = static_cast<int>(integerOf(object, "pulseMs", 0));
    d.closed = flagOf(object, "closed");
    return d;
}

std::vector<BenchDevice> devices(const Value& object, std::string_view key)
{
    std::vector<BenchDevice> out;
    if (const Value* list = object.find(key); list && list->isList()) {
        for (const Value& item : list->items()) {
            if (item.isMap()) {
                out.push_back(device(item));
            }
        }
    }
    return out;
}

} // namespace

std::string Event::text(std::string_view key) const
{
    return textOf(object, key);
}

int64_t Event::integer(std::string_view key, int64_t fallback) const
{
    return integerOf(object, key, fallback);
}

bool Event::flag(std::string_view key) const
{
    return flagOf(object, key);
}

std::optional<Event> parseEvent(std::string_view line)
{
    if (line.find('{') == std::string_view::npos) {
        return std::nullopt;
    }
    io::YamlParseResult parsed = io::parseJson(std::string(line));
    if (!parsed.error.empty() || !parsed.document.isMap()) {
        return std::nullopt;
    }
    Event event;
    event.ev = textOf(parsed.document, "ev");
    if (event.ev.empty()) {
        return std::nullopt;
    }
    event.id = integerOf(parsed.document, "id", 0);
    event.object = std::move(parsed.document);
    return event;
}

Argument arg(std::string key, std::string text)
{
    Argument a;
    a.key = std::move(key);
    a.text = std::move(text);
    return a;
}

Argument arg(std::string key, const char* text)
{
    return arg(std::move(key), std::string(text));
}

Argument arg(std::string key, int64_t number)
{
    Argument a;
    a.key = std::move(key);
    a.kind = Argument::Kind::Integer;
    a.number = number;
    return a;
}

Argument arg(std::string key, int number)
{
    return arg(std::move(key), static_cast<int64_t>(number));
}

Argument flagArg(std::string key, bool flag)
{
    Argument a;
    a.key = std::move(key);
    a.kind = Argument::Kind::Flag;
    a.flag = flag;
    return a;
}

std::string command(std::string_view cmd, int64_t id, const std::vector<Argument>& args)
{
    std::string out = "{\"cmd\":" + jsonString(cmd) + ",\"id\":" + std::to_string(id);
    for (const Argument& a : args) {
        out += "," + jsonString(a.key) + ":";
        switch (a.kind) {
        case Argument::Kind::String:
            out += jsonString(a.text);
            break;
        case Argument::Kind::Integer:
            out += std::to_string(a.number);
            break;
        case Argument::Kind::Flag:
            out += a.flag ? "true" : "false";
            break;
        }
    }
    return out + "}";
}

BoardReport boardReport(const Event& event)
{
    BoardReport r;
    r.board = static_cast<int>(event.integer("board"));
    r.responded = event.flag("responded");
    r.type = event.text("type");
    r.firmware = event.text("firmware");
    r.buildId = event.text("buildId");
    r.adminProtocol = event.text("adminProtocol");
    r.capabilities = static_cast<int>(event.integer("capabilities", 0));
    r.validated = event.flag("validated");
    return r;
}

BoardStats boardStats(const Event& event)
{
    BoardStats s;
    s.board = static_cast<int>(event.integer("board"));
    s.responded = event.flag("responded");
    s.powerOn = event.flag("powerOn");
    s.coinDoorClosed = event.flag("coinDoorClosed");
    s.resetCause = static_cast<int>(event.integer("resetCause", 0));
    s.lastStart = event.text("lastStart");
    s.rxFrames = event.integer("rxFrames", 0);
    s.rxCrcFail = event.integer("rxCrcFail", 0);
    s.txFrames = event.integer("txFrames", 0);
    s.selected = event.integer("selected", 0);
    return s;
}

BoardDiagnostics boardDiagnostics(const Event& event)
{
    BoardDiagnostics d;
    d.board = static_cast<int>(event.integer("board"));
    d.responded = event.flag("responded");
    if (const Value* fields = event.object.find("fields"); fields && fields->isMap()) {
        for (const auto& [name, v] : fields->members()) {
            d.fields.emplace_back(name, v.toInteger().value_or(0));
        }
    }
    return d;
}

PlanEntry planEntry(const Event& event)
{
    PlanEntry p;
    p.board = static_cast<int>(event.integer("board"));
    p.decision = event.text("decision");
    p.from = event.text("from");
    p.fromBuild = event.text("fromBuild");
    p.to = event.text("to");
    p.toBuild = event.text("toBuild");
    p.image = event.text("image");
    return p;
}

Bench bench(const Event& event)
{
    Bench b;
    b.coils = devices(event.object, "coils");
    b.switches = devices(event.object, "switches");
    b.lamps = devices(event.object, "lamps");
    b.maxPulseMs = static_cast<int>(event.integer("maxPulseMs", 0));
    return b;
}

uint32_t firmwareOrdinal(std::string_view version)
{
    uint32_t parts[3] = {0, 0, 0};
    size_t start = 0;
    for (int i = 0; i < 3; ++i) {
        const size_t end = i < 2 ? version.find('.', start) : version.size();
        if (end == std::string_view::npos || end == start) {
            return 0;
        }
        const std::string_view piece = version.substr(start, end - start);
        unsigned value = 0;
        const auto [ptr, ec] = std::from_chars(piece.data(), piece.data() + piece.size(), value);
        if (ec != std::errc() || ptr != piece.data() + piece.size() || value > 255) {
            return 0;
        }
        parts[i] = value;
        start = end + 1;
    }
    return (parts[0] << 16) | (parts[1] << 8) | parts[2];
}

std::optional<FirmwareName> parseFirmwareName(std::string_view fileName)
{
    constexpr std::string_view kSuffix = ".uf2";
    if (fileName.size() <= kSuffix.size() ||
        fileName.substr(fileName.size() - kSuffix.size()) != kSuffix) {
        return std::nullopt;
    }
    const std::string_view stem = fileName.substr(0, fileName.size() - kSuffix.size());
    const size_t dash = stem.rfind('-');
    if (dash == std::string_view::npos || dash == 0) {
        return std::nullopt;
    }
    FirmwareName name;
    name.type = std::string(stem.substr(0, dash));
    std::string_view version = stem.substr(dash + 1);
    if (const size_t plus = version.find('+'); plus != std::string_view::npos) {
        name.buildId = std::string(version.substr(plus + 1));
        version = version.substr(0, plus);
        if (name.buildId.empty() || name.buildId.size() > 8 ||
            name.buildId.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
            return std::nullopt;
        }
    }
    if (firmwareOrdinal(version) == 0 && version != "0.0.0") {
        return std::nullopt;
    }
    name.version = std::string(version);
    return name;
}

std::map<std::string, std::string> newestFirmware(const std::vector<std::string>& fileNames)
{
    std::map<std::string, std::string> newest;
    for (const std::string& file : fileNames) {
        const std::optional<FirmwareName> name = parseFirmwareName(file);
        if (!name) {
            continue;
        }
        std::string& best = newest[name->type];
        if (best.empty() || firmwareOrdinal(name->version) > firmwareOrdinal(best)) {
            best = name->version;
        }
    }
    return newest;
}

} // namespace ppucconfig::bus
