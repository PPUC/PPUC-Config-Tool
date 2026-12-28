#include "sim/FrameDecode.h"
#include "model/Lamps.h"
#include "model/Platforms.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <set>

namespace ppucconfig::sim {

namespace {

using model::Component;
using model::ComponentKind;

// io-boards PPUCProtocolV2.h: the header, then the payload.
constexpr std::size_t kHeader = 5;
// io-boards Event.h.
constexpr int kTopicLedString = 103;
constexpr int kTopicLamps = 108;
constexpr int kTopicPwm = 112;
constexpr int kTopicSwitches = 115;
constexpr int kKeyPort = 80;
constexpr int kKeyNumber = 78;
// How far back a frame's context is looked for: a device's configuration is a few dozen frames,
// an output frame's predecessor a handful.
constexpr std::size_t kLookBack = 4000;

std::string text(const char* format, auto... args)
{
    char buffer[512];
    std::snprintf(buffer, sizeof(buffer), format, args...);
    return buffer;
}

uint32_t u16(const std::vector<uint8_t>& b, std::size_t at)
{
    return at + 1 < b.size() ? static_cast<uint32_t>(b[at] << 8 | b[at + 1]) : 0;
}

uint32_t u32(const std::vector<uint8_t>& b, std::size_t at)
{
    return at + 3 < b.size()
        ? static_cast<uint32_t>(b[at]) << 24 | static_cast<uint32_t>(b[at + 1]) << 16
            | static_cast<uint32_t>(b[at + 2]) << 8 | b[at + 3]
        : 0;
}

std::string sender(int board) { return board < 0 ? "host" : "board " + std::to_string(board); }

// The project's devices by board and GPIO and by number.
class Names {
public:
    explicit Names(const model::Game* game)
        : m_game(game)
    {
        if (!game) {
            return;
        }
        for (const Component* board : game->ofKind(ComponentKind::Board)) {
            m_boards[board->id] = static_cast<int>(model::intField(board->fields, "number", -1));
        }
    }

    // "Right Jet (output 13)", or what is known.
    [[nodiscard]] static std::string label(const Component& c, const char* what, int number)
    {
        const std::string description = model::textField(c.fields, "description");
        const std::string numbered
            = number >= 0 ? std::string(what) + " " + std::to_string(number) : std::string(what);
        return description.empty() ? numbered : description + " (" + numbered + ")";
    }

    [[nodiscard]] const Component* onPort(ComponentKind kind, int board, int port) const
    {
        if (!m_game) {
            return nullptr;
        }
        for (const Component* c : m_game->ofKind(kind)) {
            const auto b = m_boards.find(model::textField(c->fields, "board"));
            if (b != m_boards.end() && b->second == board
                && model::intField(c->fields, "port", -1) == port) {
                return c;
            }
        }
        return nullptr;
    }

    [[nodiscard]] const Component* numbered(std::initializer_list<ComponentKind> kinds, int number,
        const std::function<bool(const Component&)>& wanted = nullptr) const
    {
        if (!m_game || number < 0) {
            return nullptr;
        }
        for (const ComponentKind kind : kinds) {
            for (const Component* c : m_game->ofKind(kind)) {
                if (model::runtimeNumber(*c) == number && (!wanted || wanted(*c))) {
                    return c;
                }
            }
        }
        return nullptr;
    }

    // A flasher LED carries the number of the coil that fires it, not a lamp's: it is a coil
    // here (when no output has the number), never a lamp. Dirty Harry has LED "Left Popper"
    // (flasher 14) beside lamp 14 "Magnum Jets".
    [[nodiscard]] std::string coil(int number) const
    {
        const Component* c = numbered({ ComponentKind::Output }, number,
            [](const Component& c) { return !model::isGiOutput(c); });
        if (!c) {
            c = numbered({ ComponentKind::Led }, number, [](const Component& c) {
                return model::textField(c.fields, "ledRole") == "flasher";
            });
        }
        return c ? label(*c, "coil", number) : "coil " + std::to_string(number);
    }
    [[nodiscard]] std::string lamp(int number) const
    {
        const Component* c
            = numbered({ ComponentKind::Led, ComponentKind::MatrixLamp, ComponentKind::Output },
                number, [](const Component& c) {
                    if (c.kind == ComponentKind::Led) {
                        const std::string role = model::textField(c.fields, "ledRole");
                        return role.empty() || role == "lamp";
                    }
                    return c.kind != ComponentKind::Output
                        || model::textField(c.fields, "type") == "lamp"
                        || model::textField(c.fields, "type") == "flasher";
                });
        if (!c && m_game) {
            // One of the three lamps an LED mixes.
            for (const Component* led : m_game->ofKind(ComponentKind::Led)) {
                const std::vector<int64_t> lamps = model::lampsOf(*led);
                if (std::find(lamps.begin(), lamps.end(), number) != lamps.end()) {
                    c = led;
                    break;
                }
            }
        }
        return c ? label(*c, "lamp", number) : "lamp " + std::to_string(number);
    }
    [[nodiscard]] std::string switchName(int number) const
    {
        const Component* c
            = numbered({ ComponentKind::Switch, ComponentKind::MatrixSwitch }, number);
        return c ? label(*c, "switch", number) : "switch " + std::to_string(number);
    }

private:
    const model::Game* m_game;
    std::map<std::string, int> m_boards;
};

// "a, b, c and 4 more".
std::string list(const std::vector<std::string>& items, std::size_t most)
{
    if (items.empty()) {
        return "none";
    }
    std::string out;
    for (std::size_t i = 0; i < items.size() && i < most; ++i) {
        out += (i ? ", " : "") + items[i];
    }
    if (items.size() > most) {
        out += " and " + std::to_string(items.size() - most) + " more";
    }
    return out;
}

// The set bits of a bitmap, as the device numbers the mapping gave them.
std::vector<int> setBits(
    const std::vector<uint8_t>& b, std::size_t at, int bits, const std::map<int, int>& numbers)
{
    std::vector<int> out;
    for (int i = 0; i < bits; ++i) {
        const std::size_t byte = at + static_cast<std::size_t>(i / 8);
        if (byte < b.size() && (b[byte] >> (i % 8) & 1)) {
            const auto number = numbers.find(i);
            out.push_back(number == numbers.end() ? -1 - i : number->second);
        }
    }
    return out;
}

// What changed between two sets of numbers: "+a, −b".
std::string changes(const std::vector<int>& before, const std::vector<int>& now,
    const std::function<std::string(int)>& name, std::size_t most)
{
    const std::set<int> a(before.begin(), before.end());
    const std::set<int> b(now.begin(), now.end());
    std::vector<std::string> items;
    for (const int n : b) {
        if (!a.count(n)) {
            items.push_back("+" + name(n));
        }
    }
    for (const int n : a) {
        if (!b.count(n)) {
            items.push_back("−" + name(n));
        }
    }
    return items.empty() ? std::string() : list(items, most);
}

std::string statusText(uint8_t status)
{
    // io-boards PPUCProtocolV2.h, kStatus*.
    std::vector<std::string> parts;
    const std::pair<uint8_t, const char*> flags[]
        = { { 0x01, "in sync" }, { 0x02, "needs setup" }, { 0x04, "mapping incomplete" },
              { 0x08, "sequence gap" }, { 0x10, "parser resynced" }, { 0x20, "switch overflow" } };
    for (const auto& [bit, name] : flags) {
        if (status & bit) {
            parts.push_back(name);
        }
    }
    return parts.empty() ? "status 0" : list(parts, 6);
}

// A setting's value as it is meant: milliseconds, a colour, a yes or no.
std::string valueText(int topic, int key, uint32_t value)
{
    const bool time = (topic == kTopicPwm && (key == 77 || key == 84 || key == 65 || key == 101))
        || (topic == kTopicSwitches && key == 77);
    if (time) {
        return std::to_string(value) + " ms";
    }
    if (key == 67 || key == 95 || key == 96) {
        return text("#%06x", value & 0xffffff);
    }
    if (key == 86 || key == 97) {
        return value ? "yes" : "no";
    }
    if (key == kKeyPort
        && (topic == kTopicPwm || topic == kTopicSwitches || topic == kTopicLedString)) {
        return "GPIO " + std::to_string(value);
    }
    if (key == kKeyNumber && topic == kTopicLamps && value > 0xff) {
        // An LED that mixes three lamps: red, green and blue in one value (io-boards Event.h).
        return std::to_string(value & 0xff) + "/" + std::to_string((value >> 8) & 0xff) + "/"
            + std::to_string((value >> 16) & 0xff);
    }
    return std::to_string(value);
}

struct Tuple {
    int board = -1;
    int topic = -1;
    int step = -1;
    int key = -1;
    uint32_t value = 0;
};

std::optional<Tuple> configTuple(const Frame& f)
{
    const std::vector<uint8_t> b = frameBytes(f);
    if (f.type != "config" || b.size() < kHeader + 8) {
        return std::nullopt;
    }
    return Tuple { b[kHeader], b[kHeader + 1], b[kHeader + 2], b[kHeader + 3],
        u32(b, kHeader + 4) };
}

// The device a config tuple is about: its configuration began with its GPIO or its number.
std::string deviceOf(
    const std::deque<Frame>& frames, std::size_t index, const Tuple& tuple, const Names& names)
{
    std::optional<uint32_t> port;
    std::optional<uint32_t> number;
    const std::size_t stop = index > kLookBack ? index - kLookBack : 0;
    for (std::size_t i = index + 1; i-- > stop;) {
        const Frame& f = frames[i];
        if (f.board >= 0 || f.type != "config" || !f.crc) {
            continue;
        }
        const std::optional<Tuple> t = configTuple(f);
        if (!t || t->board != tuple.board || t->topic != tuple.topic) {
            continue;
        }
        if (t->key == kKeyPort && !port) {
            port = t->value;
        } else if (t->key == kKeyNumber && !number) {
            number = t->value;
        }
        if (t->step == 0) {
            break;
        }
    }
    // Its number comes after the GPIO: look forward too, a few frames.
    for (std::size_t i = index + 1; !number && i < frames.size() && i < index + 8; ++i) {
        const std::optional<Tuple> t = frames[i].board < 0 ? configTuple(frames[i]) : std::nullopt;
        if (t && t->board == tuple.board && t->topic == tuple.topic) {
            if (t->step == 0) {
                break;
            }
            if (t->key == kKeyNumber) {
                number = t->value;
            }
        }
    }
    // An LED that mixes three lamps goes by the first of them.
    const int n = number ? static_cast<int>(tuple.topic == kTopicLamps ? *number & 0xff : *number)
                         : -1;
    const Component* c = nullptr;
    const char* what = "";
    switch (tuple.topic) {
    case kTopicPwm:
        what = "output";
        c = port ? names.onPort(ComponentKind::Output, tuple.board, static_cast<int>(*port))
                 : nullptr;
        c = c ? c : names.numbered({ ComponentKind::Output }, n);
        break;
    case kTopicSwitches:
        what = "switch";
        c = port ? names.onPort(ComponentKind::Switch, tuple.board, static_cast<int>(*port))
                 : nullptr;
        c = c ? c : names.numbered({ ComponentKind::Switch }, n);
        break;
    case kTopicLedString:
        what = "LED string";
        c = port ? names.onPort(ComponentKind::LedString, tuple.board, static_cast<int>(*port))
                 : nullptr;
        break;
    case kTopicLamps:
        what = "lamp";
        c = names.numbered({ ComponentKind::Led, ComponentKind::MatrixLamp }, n);
        break;
    default:
        break;
    }
    if (tuple.topic != kTopicPwm && tuple.topic != kTopicSwitches
        && tuple.topic != kTopicLedString && tuple.topic != kTopicLamps) {
        // A board-wide setting: no device of its own.
        return { };
    }
    std::string out = port ? "GPIO " + std::to_string(*port) : std::string();
    if (c) {
        const std::string name = Names::label(*c, what, n);
        out += out.empty() ? name : " (" + name + ")";
    } else if (n >= 0 && tuple.topic != kTopicLedString) {
        out += (out.empty() ? "" : ", ") + std::string(what) + " " + std::to_string(n);
    }
    return out;
}

std::string setting(
    const std::deque<Frame>& frames, std::size_t index, const Tuple& t, const Names& names)
{
    const std::string device = deviceOf(frames, index, t, names);
    std::string value = valueText(t.topic, t.key, t.value);
    // The coin door's and the tilt's switch, the game-on solenoid: by name.
    if (t.key == kKeyNumber && (t.topic == 113 || t.topic == 117)) {
        value = names.switchName(static_cast<int>(t.value));
    } else if (t.key == kKeyNumber && t.topic == 114) {
        value = names.coil(static_cast<int>(t.value));
    }
    return "Board " + std::to_string(t.board) + " · " + configTopicName(t.topic)
        + (device.empty() ? std::string() : " " + device) + ": " + configKeyName(t.topic, t.key)
        + " = " + value;
}

// The host's or one board's frame of a type before `index`.
const Frame* before(
    const std::deque<Frame>& frames, std::size_t index, int board, const std::string& type)
{
    const std::size_t stop = index > kLookBack ? index - kLookBack : 0;
    for (std::size_t i = index; i-- > stop;) {
        if (frames[i].board == board && frames[i].type == type && frames[i].crc) {
            return &frames[i];
        }
    }
    return nullptr;
}

} // namespace

FrameText describeFrame(const MachineState& state, std::size_t index, const model::Game* game)
{
    FrameText out;
    const std::deque<Frame>& frames = state.frames();
    if (index >= frames.size()) {
        return out;
    }
    const Frame& f = frames[index];
    const Names names(game);
    const BusMapping& mapping = state.busMapping();
    const std::vector<uint8_t> b = frameBytes(f);
    auto line = [&](std::string s) { out.lines.push_back(std::move(s)); };
    line(text("%s frame from %s, %d bytes, %.0f µs on the wire", f.type.c_str(),
        sender(f.board).c_str(), f.length, f.duration * 1e6));
    if (f.collision) {
        out.summary = "Collision: two senders at once, nobody could read it";
        line(out.summary + ".");
        return out;
    }
    if (!f.crc) {
        out.summary = f.type == "noise" ? "No frame: bytes that do not frame"
                                        : "CRC wrong: " + f.type + " frame damaged";
        line(out.summary + ".");
        return out;
    }
    if (f.sequence >= 0) {
        line("Switch token to " + (f.next < 0 ? std::string("nobody") : sender(f.next))
            + ", sequence " + std::to_string(f.sequence) + ", epoch " + std::to_string(f.epoch));
    }
    const std::size_t p = kHeader;
    if (f.type == "config") {
        if (const std::optional<Tuple> t = configTuple(f)) {
            out.summary = setting(frames, index, *t, names);
        }
    } else if (f.type == "configAck" && b.size() >= p + 5) {
        const Tuple ack { b[p], b[p + 1], b[p + 2], b[p + 3], 0 };
        const char* status = b[p + 4] == 0 ? "accepted" : "rejected";
        // The config frame it answers: the value, and the device.
        std::optional<std::pair<std::size_t, Tuple>> asked;
        const std::size_t stop = index > 64 ? index - 64 : 0;
        for (std::size_t i = index; i-- > stop && !asked;) {
            const std::optional<Tuple> t
                = frames[i].board < 0 ? configTuple(frames[i]) : std::nullopt;
            if (t && t->board == ack.board && t->topic == ack.topic && t->step == ack.step
                && t->key == ack.key) {
                asked = std::make_pair(i, *t);
            }
        }
        out.summary = asked
            ? setting(frames, asked->first, asked->second, names) + " → " + status
            : "Board " + std::to_string(ack.board) + " · " + configTopicName(ack.topic) + ": "
                + configKeyName(ack.topic, ack.key) + " → " + status;
    } else if (f.type == "output") {
        const int coilBytes = (mapping.coilBits + 7) / 8;
        const int lampBytes = (mapping.lampBits + 7) / 8;
        auto coilsOf = [&](const std::vector<uint8_t>& bytes) {
            return setBits(bytes, p, mapping.coilBits,
                mapping.numbers.count(1) ? mapping.numbers.at(1) : std::map<int, int>());
        };
        auto lampsOf = [&](const std::vector<uint8_t>& bytes) {
            return setBits(bytes, p + static_cast<std::size_t>(coilBytes), mapping.lampBits,
                mapping.numbers.count(2) ? mapping.numbers.at(2) : std::map<int, int>());
        };
        auto coilName
            = [&](int n) { return n < 0 ? "coil bit " + std::to_string(-1 - n) : names.coil(n); };
        auto lampName
            = [&](int n) { return n < 0 ? "lamp bit " + std::to_string(-1 - n) : names.lamp(n); };
        const std::vector<int> coils = coilsOf(b);
        const std::vector<int> lamps = lampsOf(b);
        std::string gi;
        const std::size_t giAt = p + static_cast<std::size_t>(coilBytes + lampBytes);
        for (std::size_t i = 0; i < 5 && giAt + i / 2 < b.size(); ++i) {
            const uint8_t byte = b[giAt + i / 2];
            gi += (i ? "/" : "") + std::to_string(i % 2 ? byte & 0x0f : byte >> 4);
        }
        std::vector<std::string> coilNames;
        for (const int n : coils) {
            coilNames.push_back(coilName(n));
        }
        std::vector<std::string> lampNames;
        for (const int n : lamps) {
            lampNames.push_back(lampName(n));
        }
        line("Coils on: " + list(coilNames, 40));
        line("Lamps on: " + list(lampNames, 60));
        line("GI: " + gi);
        std::string changed;
        if (const Frame* previous = before(frames, index, -1, "output")) {
            const std::vector<uint8_t> was = frameBytes(*previous);
            const std::string c = changes(coilsOf(was), coils, coilName, 40);
            const std::string l = changes(lampsOf(was), lamps, lampName, 60);
            changed = c.empty() ? l : l.empty() ? c : c + ", " + l;
            line("Changed since the host's frame before: "
                + (changed.empty() ? "nothing" : changed));
        }
        out.summary = "Coils " + list(coilNames, 2) + "; " + std::to_string(lamps.size())
            + (lamps.size() == 1 ? " lamp on; GI " : " lamps on; GI ") + gi
            + (changed.empty() ? "" : "; changed " + changed);
    } else if (f.type == "switches" && b.size() >= p + 4) {
        const std::map<int, int> numbers
            = mapping.numbers.count(3) ? mapping.numbers.at(3) : std::map<int, int>();
        auto closedOf = [&](const std::vector<uint8_t>& bytes) {
            return setBits(bytes, p + 4, mapping.switchBits, numbers);
        };
        auto name = [&](int n) {
            return n < 0 ? "switch bit " + std::to_string(-1 - n) : names.switchName(n);
        };
        const std::vector<int> closed = closedOf(b);
        std::vector<std::string> closedNames;
        for (const int n : closed) {
            closedNames.push_back(name(n));
        }
        line("Closed: " + list(closedNames, 60));
        line("Status: " + statusText(b[p + 2]));
        std::string changed;
        if (const Frame* previous = before(frames, index, f.board, "switches")) {
            changed = changes(closedOf(frameBytes(*previous)), closed, name, 20);
            line("Changed since its frame before: " + (changed.empty() ? "nothing" : changed));
        }
        out.summary
            = "Closed: " + list(closedNames, 3) + (changed.empty() ? "" : "; changed " + changed);
    } else if (f.type == "noChange" && b.size() >= p + 4) {
        out.summary = "No switch changed; " + statusText(b[p + 2]);
    } else if (f.type == "setup" && b.size() >= p + 6) {
        out.summary = text(
            "Set up: %u coil, %u lamp and %u switch bits", u16(b, p), u16(b, p + 2), u16(b, p + 4));
    } else if (f.type == "mapping" && b.size() >= p + 6) {
        const int domain = b[p];
        const int bit = static_cast<int>(u16(b, p + 2));
        const int number = static_cast<int>(u16(b, p + 4));
        const std::string device = domain == 1 ? names.coil(number)
            : domain == 2                      ? names.lamp(number)
            : domain == 3                      ? names.switchName(number)
                                               : "device " + std::to_string(number);
        const char* kind = domain == 1 ? "Coil"
            : domain == 2              ? "Lamp"
            : domain == 3              ? "Switch"
                                       : "";
        out.summary = std::string(kind) + " bit " + std::to_string(bit) + " is " + device;
    } else if (f.type == "admin") {
        out.summary = f.info.empty() ? std::string("Administration") : f.info;
        if (!out.summary.empty()) {
            out.summary[0]
                = static_cast<char>(std::toupper(static_cast<unsigned char>(out.summary[0])));
        }
    } else if (f.type == "restart" || f.type == "reset") {
        out.summary = f.type == "restart" ? "Restart: every board starts its session again"
                                          : "Reset: every board reboots";
    } else {
        out.summary = f.info.empty() ? f.type : f.type + ": " + f.info;
    }
    if (out.summary.empty()) {
        out.summary = f.info.empty() ? f.type : f.info;
    }
    // The summary goes second, under the first line. Appended and rotated into place rather than
    // inserted: GCC 13 at -O3 reports a false -Warray-bounds for vector<string>::insert here.
    out.lines.push_back(out.summary);
    std::rotate(out.lines.begin() + 1, out.lines.end() - 1, out.lines.end());
    return out;
}

} // namespace ppucconfig::sim
