#include "sim/MachineState.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "io/Json.h"
#include "model/Platforms.h"
#include "model/Schema.h"
#include "text/Message.h"

namespace ppucconfig::sim {

namespace {

using value::Value;

std::string text(const Value& object, std::string_view key)
{
    const Value* v = object.find(key);
    return v && v->isScalar() ? v->text() : std::string();
}

int64_t integer(const Value& object, std::string_view key, int64_t fallback = -1)
{
    const Value* v = object.find(key);
    if (!v) {
        return fallback;
    }
    if (const std::optional<int64_t> i = v->toInteger()) {
        return *i;
    }
    return fallback;
}

double number(const Value& object, std::string_view key)
{
    const Value* v = object.find(key);
    return v ? v->toDouble().value_or(0) : 0;
}

bool flag(const Value& object, std::string_view key)
{
    const Value* v = object.find(key);
    return v && v->toBool().value_or(false);
}

// How long after a switch closed an output that goes on is still taken to have followed from
// it: a board's fast switch fires within a millisecond, a game answers within a few frames.
constexpr double kFastSwitchWindow = 0.05;
constexpr double kGameWindow = 0.25;

} // namespace

void MachineState::clear() { *this = MachineState(); }

const Event* MachineState::event(uint64_t seq) const
{
    // The journal is in seq order.
    const auto it = std::lower_bound(m_journal.begin(), m_journal.end(), seq,
        [](const Event& e, uint64_t s) { return e.seq < s; });
    return it != m_journal.end() && it->seq == seq ? &*it : nullptr;
}

bool MachineState::outputOn(int board, int pin) const
{
    const auto b = m_boards.find(board);
    if (b == m_boards.end()) {
        return false;
    }
    const auto level = b->second.levels.find(pin);
    return level != b->second.levels.end() && level->second.first > 0;
}

std::vector<const Event*> MachineState::effectsOf(uint64_t seq) const
{
    std::set<uint64_t> causes { seq };
    std::vector<const Event*> effects;
    for (const Event& e : m_journal) {
        if (e.seq <= seq || e.cause == 0) {
            continue;
        }
        if (causes.count(e.cause)) {
            causes.insert(e.seq);
            effects.push_back(&e);
        }
    }
    return effects;
}

void MachineState::link(Event& event) const
{
    if (event.kind != Event::Kind::Output && event.kind != Event::Kind::Lamp) {
        return;
    }
    if (!event.on) {
        // Off: it followed from going on.
        for (auto it = m_journal.rbegin(); it != m_journal.rend(); ++it) {
            if (it->kind == event.kind && it->board == event.board && it->pin == event.pin
                && it->number == event.number && it->on) {
                event.cause = it->seq;
                event.origin = Event::Origin::Board;
                break;
            }
        }
        return;
    }
    // On: fired by its own board for a fast switch that just closed?
    const auto board = m_boards.find(event.board);
    if (board != m_boards.end() && event.kind == Event::Kind::Output) {
        for (const WiredOutput& output : board->second.outputs) {
            if (output.pin != event.pin || output.fastSwitch == 0) {
                continue;
            }
            for (auto it = m_journal.rbegin(); it != m_journal.rend(); ++it) {
                if (event.t - it->t > kFastSwitchWindow) {
                    break;
                }
                if (it->kind == Event::Kind::Switch && it->on && it->number == output.fastSwitch) {
                    event.cause = it->seq;
                    event.origin = Event::Origin::Board;
                    return;
                }
            }
        }
    }
    // Else the game: the last switch that closed shortly before. A guess, which the views say.
    for (auto it = m_journal.rbegin(); it != m_journal.rend(); ++it) {
        if (event.t - it->t > kGameWindow) {
            break;
        }
        if (it->kind == Event::Kind::Switch && it->on) {
            event.cause = it->seq;
            event.origin = Event::Origin::Game;
            return;
        }
    }
}

const Channel* MachineState::channel(const ChannelKey& key) const
{
    const auto it = m_channels.find(key);
    return it == m_channels.end() ? nullptr : &it->second;
}

std::optional<uint32_t> MachineState::valueAt(const ChannelKey& key, double t) const
{
    const Channel* c = channel(key);
    if (!c || c->samples.empty()) {
        return std::nullopt;
    }
    const auto after = std::upper_bound(c->samples.begin(), c->samples.end(), t,
        [](double at, const Sample& sample) { return at < sample.t; });
    if (after == c->samples.begin()) {
        return std::nullopt;
    }
    return std::prev(after)->value;
}

std::optional<ChannelKey> MachineState::channelOf(const Event& event)
{
    switch (event.kind) {
    case Event::Kind::Switch:
        return ChannelKey { ChannelKey::Kind::Switch, -1, -1, -1, event.number };
    case Event::Kind::Output:
        return ChannelKey { ChannelKey::Kind::Output, event.board, event.pin, -1, -1 };
    case Event::Kind::Lamp:
        return ChannelKey { ChannelKey::Kind::Lamp, -1, -1, -1, event.number };
    default:
        return std::nullopt;
    }
}

Channel& MachineState::channelFor(const ChannelKey& key, int board)
{
    Channel& c = m_channels[key];
    c.key = key;
    if (board >= 0) {
        c.board = board;
    }
    return c;
}

void MachineState::sample(Channel& channel, double t, uint32_t value)
{
    if (!channel.samples.empty() && channel.samples.back().value == value) {
        return;
    }
    // The simulator's order is time order; a late line does not go back in time.
    if (!channel.samples.empty()) {
        t = std::max(t, channel.samples.back().t);
    }
    channel.samples.push_back({ t, value });
    if (++m_traceSize > m_traceLimit) {
        trim();
    }
}

void MachineState::trim()
{
    // The older half of the run goes; each channel keeps where it stood when the trace now
    // begins.
    const double cut = m_traceBegin + (m_now - m_traceBegin) / 2;
    m_traceSize = 0;
    for (auto& [key, c] : m_channels) {
        const auto first = std::lower_bound(c.samples.begin(), c.samples.end(), cut,
            [](const Sample& sample, double at) { return sample.t < at; });
        if (first != c.samples.begin()) {
            auto standing = std::prev(first);
            standing->t = cut;
            c.samples.erase(c.samples.begin(), standing);
        }
        m_traceSize += c.samples.size();
    }
    m_traceBegin = cut;
}

void MachineState::record(Event event)
{
    link(event);
    m_journal.push_back(std::move(event));
    while (m_journal.size() > kJournalSize) {
        m_journal.pop_front();
    }
}

bool MachineState::apply(std::string_view line)
{
    if (line.empty() || line.front() != '{') {
        return false;
    }
    const io::YamlParseResult parsed = io::parseJson(std::string(line));
    if (!parsed.error.empty() || !parsed.document.isMap()) {
        return false;
    }
    const Value& o = parsed.document;
    const std::string ev = text(o, "ev");
    Event e;
    e.seq = static_cast<uint64_t>(integer(o, "seq", 0));
    e.t = number(o, "t");
    e.board = static_cast<int>(integer(o, "board"));
    m_now = std::max(m_now, e.t);
    Board* board = nullptr;
    if (e.board >= 0) {
        board = &m_boards[e.board];
        board->address = e.board;
    }

    if (ev == "framesDropped") {
        m_framesDropped.push_back({ e.t, static_cast<uint64_t>(integer(o, "count", 0)) });
        return true;
    }
    if (ev == "frame") {
        Frame frame;
        frame.start = number(o, "start");
        frame.duration = number(o, "us") / 1e6;
        frame.board = e.board;
        frame.type = text(o, "type");
        frame.crc = flag(o, "crc");
        frame.collision = flag(o, "collision");
        frame.length = static_cast<int>(integer(o, "len", 0));
        frame.next = static_cast<int>(integer(o, "next"));
        frame.sequence = static_cast<int>(integer(o, "fseq"));
        frame.epoch = static_cast<int>(integer(o, "epoch"));
        frame.flags = static_cast<int>(integer(o, "flags"));
        frame.info = text(o, "info");
        frame.hex = text(o, "hex");
        m_frameSenders.insert(frame.board);
        if (frame.board < 0 && frame.crc) {
            // The host's setup and mapping: what the bits of the next frames are.
            const std::vector<uint8_t> b = frameBytes(frame);
            auto u16 = [&](std::size_t at) { return b[at] << 8 | b[at + 1]; };
            if (frame.type == "setup" && b.size() >= 13) {
                m_busMapping = BusMapping();
                m_busMapping.coilBits = u16(5);
                m_busMapping.lampBits = u16(7);
                m_busMapping.switchBits = u16(9);
            } else if (frame.type == "mapping" && b.size() >= 13) {
                m_busMapping.numbers[b[5]][u16(7)] = u16(9);
            } else if (frame.type == "restart" || frame.type == "reset") {
                m_busMapping = BusMapping();
            }
        }
        // In time order: a frame of one sender may be told after a later one of another.
        auto at = m_frames.end();
        while (at != m_frames.begin() && std::prev(at)->start > frame.start) {
            --at;
        }
        m_frames.insert(at, std::move(frame));
        if (m_frames.size() > kFrameSize) {
            m_frames.erase(m_frames.begin(), m_frames.begin() + kFrameSize / 2);
        }
        return true;
    }
    if (ev == "switch") {
        e.kind = Event::Kind::Switch;
        e.number = static_cast<int>(integer(o, "number"));
        e.pin = static_cast<int>(integer(o, "pin"));
        e.position = static_cast<int>(integer(o, "position"));
        e.on = flag(o, "closed");
        if (e.on) {
            m_closed.insert(e.number);
        } else {
            m_closed.erase(e.number);
        }
        auto mark = [&](std::set<int>& closed, int at) {
            if (e.on) {
                closed.insert(at);
            } else {
                closed.erase(at);
            }
        };
        if (board && e.pin >= 0) {
            mark(board->closedPins, e.pin);
        }
        if (board && e.position >= 0) {
            mark(board->closedPositions, e.position);
        }
        sample(channelFor(*channelOf(e), e.board), e.t, e.on ? 1 : 0);
        record(std::move(e));
        return true;
    }
    if (ev == "pin") {
        if (!board) {
            return false;
        }
        e.kind = Event::Kind::Output;
        e.pin = static_cast<int>(integer(o, "pin"));
        e.value = static_cast<uint32_t>(integer(o, "value", 0));
        e.range = static_cast<uint32_t>(std::max<int64_t>(1, integer(o, "range", 1)));
        e.role = text(o, "role");
        e.number = static_cast<int>(integer(o, "number"));
        e.onMs = integer(o, "onMs");
        e.on = e.value > 0;
        const bool wasOn = outputOn(e.board, e.pin);
        board->levels[e.pin] = { e.value, e.range };
        Channel& c = channelFor(*channelOf(e), e.board);
        c.range = e.range;
        if (!e.role.empty()) {
            c.role = e.role;
        }
        if (e.number >= 0) {
            c.number = e.number;
        }
        sample(c, e.t, e.value);
        // A change of brightness is state, not news: the journal keeps on and off.
        if (wasOn != e.on) {
            record(std::move(e));
        }
        return true;
    }
    if (ev == "lamp") {
        e.kind = Event::Kind::Lamp;
        e.number = static_cast<int>(integer(o, "number"));
        e.on = flag(o, "on");
        Channel& c = channelFor(*channelOf(e), e.board);
        c.number = e.number;
        sample(c, e.t, e.on ? 1 : 0);
        record(std::move(e));
        return true;
    }
    if (ev == "leds") {
        if (!board) {
            return false;
        }
        const int pin = static_cast<int>(integer(o, "pin"));
        auto& strip = board->leds[pin];
        if (const Value* pixels = o.find("pixels"); pixels && pixels->isMap()) {
            for (const auto& member : pixels->members()) {
                const int index = std::atoi(member.first.c_str());
                const std::string& colour = member.second.text();
                strip[index] = colour;
                // rrggbb, or wwrrggbb: the colour without the white.
                const std::string rgb
                    = colour.size() > 6 ? colour.substr(colour.size() - 6) : colour;
                const auto value = static_cast<uint32_t>(std::strtoul(rgb.c_str(), nullptr, 16));
                sample(channelFor({ ChannelKey::Kind::Led, e.board, pin, index, -1 }, e.board), e.t,
                    value);
            }
        }
        return true;
    }
    if (ev == "wiring") {
        if (!board) {
            return false;
        }
        board->switches.clear();
        board->outputs.clear();
        if (const Value* switches = o.find("switches"); switches && switches->isList()) {
            for (const Value& s : switches->items()) {
                board->switches.push_back(static_cast<int>(s.toInteger().value_or(-1)));
            }
        }
        if (const Value* outputs = o.find("outputs"); outputs && outputs->isList()) {
            for (const Value& out : outputs->items()) {
                board->outputs.push_back({ static_cast<int>(integer(out, "pin")),
                    static_cast<int>(integer(out, "number")), text(out, "role"),
                    static_cast<int>(integer(out, "maxPulseTime", 0)),
                    static_cast<int>(integer(out, "fastSwitch", 0)) });
            }
        }
        return true;
    }
    if (ev == "board") {
        if (!board) {
            return false;
        }
        board->type = text(o, "type");
        board->pio = text(o, "pio");
        board->diodes = !o.find("diodes") || flag(o, "diodes");
        return true;
    }
    if (ev == "boardState") {
        if (!board) {
            return false;
        }
        if (!text(o, "type").empty()) {
            board->type = text(o, "type");
        }
        board->state = text(o, "state");
        if (board->state != "running") {
            board->levels.clear();
            // A board that is off or crashed drives nothing.
            for (auto& [key, c] : m_channels) {
                if (key.kind == ChannelKey::Kind::Output && key.board == e.board) {
                    sample(c, e.t, 0);
                }
            }
        }
        e.kind = Event::Kind::Board;
        e.what = board->state;
        record(std::move(e));
        return true;
    }
    if (ev == "finding") {
        e.kind = Event::Kind::Finding;
        e.what = text(o, "kind");
        e.pin = static_cast<int>(integer(o, "pin"));
        e.number = static_cast<int>(integer(o, "number"));
        e.topic = static_cast<int>(integer(o, "topic"));
        e.topicIndex = static_cast<int>(integer(o, "index"));
        e.key = static_cast<int>(integer(o, "key"));
        e.value = static_cast<uint32_t>(integer(o, "value", 0));
        const bool known = std::any_of(m_findings.begin(), m_findings.end(), [&](const Event& f) {
            return f.what == e.what && f.board == e.board && f.pin == e.pin && f.number == e.number
                && f.topic == e.topic && f.topicIndex == e.topicIndex && f.key == e.key;
        });
        if (!known) {
            m_findings.push_back(e);
        }
        record(std::move(e));
        return true;
    }
    if (ev == "bus") {
        m_bus.framesPerSecond = number(o, "outputFramesPerSec");
        m_bus.wireLoad = number(o, "wireLoad");
        m_bus.chainUs = number(o, "chainUs");
        m_bus.collisions = static_cast<int>(integer(o, "collisions", 0));
        return true;
    }
    if (ev == "host") {
        m_bus.host = flag(o, "connected");
        e.kind = Event::Kind::Host;
        e.on = m_bus.host;
        record(std::move(e));
        return true;
    }
    return false;
}

// --- LiveMap

LiveMap::LiveMap(const model::Game& game)
{
    using model::ComponentKind;
    std::map<std::string, int> boardNumbers;
    for (const model::Component* board : game.ofKind(ComponentKind::Board)) {
        const int number = static_cast<int>(model::intField(board->fields, "number", -1));
        boardNumbers[board->id] = number;
        m_boards[number] = board->id;
        m_kinds[board->id] = ComponentKind::Board;
    }
    auto boardOf = [&](const model::Component& component) {
        const auto it = boardNumbers.find(model::textField(component.fields, "board"));
        return it == boardNumbers.end() ? -1 : it->second;
    };
    std::map<std::string, std::pair<int, int>> strings;
    for (const model::Component* string : game.ofKind(ComponentKind::LedString)) {
        // The simulator has the boards; what the PPUC/CPU's strings show it does not know.
        if (model::isOnCpu(game, *string)) {
            continue;
        }
        strings[string->id]
            = { boardOf(*string), static_cast<int>(model::intField(string->fields, "port", -1)) };
    }
    m_strings = strings;
    for (const auto& [id, place] : strings) {
        m_kinds[id] = ComponentKind::LedString;
    }
    for (const model::Component& component : game.components()) {
        if (component.kind == ComponentKind::Led) {
            const auto it = strings.find(model::textField(component.fields, "string"));
            if (it != strings.end()) {
                const LedPlace place { it->second.first, it->second.second,
                    static_cast<int>(model::intField(component.fields, "ledNumber", -1)) };
                m_leds[component.id] = place;
                m_kinds[component.id] = component.kind;
                if (game.isActive(component)) {
                    m_tracks.push_back({ { ChannelKey::Kind::Led, place.board, place.pin,
                                             place.index, -1 },
                        component.id, place.board, model::textField(component.fields, "ledRole"),
                        static_cast<int>(model::intField(component.fields, "number", -1)) });
                }
            }
            continue;
        }
        if (!game.isActive(component)) {
            continue;
        }
        const int number = static_cast<int>(model::runtimeNumber(component));
        switch (component.kind) {
        case ComponentKind::Switch:
        case ComponentKind::MatrixSwitch:
            m_switches[number].push_back(component.id);
            m_switchNumbers[component.id] = number;
            m_kinds[component.id] = component.kind;
            m_tracks.push_back({ { ChannelKey::Kind::Switch, -1, -1, -1, number }, component.id,
                boardOf(component), std::string(), number });
            if (component.kind == ComponentKind::Switch) {
                m_pins[component.id] = { boardOf(component),
                    static_cast<int>(model::intField(component.fields, "port", -1)) };
            }
            break;
        case ComponentKind::Output: {
            const int board = boardOf(component);
            const int pin = static_cast<int>(model::intField(component.fields, "port", -1));
            m_outputs[{ board, pin }] = component.id;
            m_pins[component.id] = { board, pin };
            m_kinds[component.id] = component.kind;
            m_tracks.push_back({ { ChannelKey::Kind::Output, board, pin, -1, -1 }, component.id,
                board, model::textField(component.fields, "type"), number });
            break;
        }
        default:
            break;
        }
    }
    // Several switches of one number are one channel: the first names it.
    for (const Track& track : m_tracks) {
        m_byChannel.emplace(track.key, track.componentId);
    }
}

std::string LiveMap::componentOf(const ChannelKey& key) const
{
    const auto it = m_byChannel.find(key);
    return it == m_byChannel.end() ? std::string() : it->second;
}

std::optional<ChannelKey> LiveMap::channelOf(const std::string& componentId) const
{
    for (const Track& track : m_tracks) {
        if (track.componentId == componentId) {
            return track.key;
        }
    }
    return std::nullopt;
}

std::vector<std::string> LiveMap::switchComponents(int number) const
{
    const auto it = m_switches.find(number);
    return it == m_switches.end() ? std::vector<std::string>() : it->second;
}

std::string LiveMap::outputComponent(int board, int pin) const
{
    const auto it = m_outputs.find({ board, pin });
    return it == m_outputs.end() ? std::string() : it->second;
}

std::string LiveMap::boardComponent(int board) const
{
    const auto it = m_boards.find(board);
    return it == m_boards.end() ? std::string() : it->second;
}

std::vector<std::string> LiveMap::componentsOf(const Event& event) const
{
    switch (event.kind) {
    case Event::Kind::Switch:
        return switchComponents(event.number);
    case Event::Kind::Output:
        if (std::string id = outputComponent(event.board, event.pin); !id.empty()) {
            return { id };
        }
        return { };
    case Event::Kind::Board:
    case Event::Kind::Finding:
        if (event.kind == Event::Kind::Finding && event.number >= 0 && event.pin < 0) {
            return switchComponents(event.number);
        }
        if (event.kind == Event::Kind::Finding && event.pin >= 0) {
            if (std::string id = outputComponent(event.board, event.pin); !id.empty()) {
                return { id };
            }
        }
        if (std::string id = boardComponent(event.board); !id.empty()) {
            return { id };
        }
        return { };
    default:
        return { };
    }
}

int LiveMap::switchNumber(const std::string& componentId) const
{
    const auto it = m_switchNumbers.find(componentId);
    return it == m_switchNumbers.end() ? -1 : it->second;
}

std::pair<int, int> LiveMap::boardPin(const std::string& componentId) const
{
    const auto it = m_pins.find(componentId);
    return it == m_pins.end() ? std::make_pair(-1, -1) : it->second;
}

bool LiveMap::isActive(const MachineState& state, const std::string& componentId) const
{
    const auto kind = m_kinds.find(componentId);
    if (kind == m_kinds.end()) {
        return false;
    }
    switch (kind->second) {
    case model::ComponentKind::Switch:
    case model::ComponentKind::MatrixSwitch:
        return state.closedSwitches().count(switchNumber(componentId)) > 0;
    case model::ComponentKind::Output: {
        const auto [board, pin] = boardPin(componentId);
        return state.outputOn(board, pin);
    }
    case model::ComponentKind::Led:
        return !ledColor(state, componentId).empty();
    case model::ComponentKind::LedString: {
        const auto [board, pin] = m_strings.at(componentId);
        const auto found = state.boards().find(board);
        if (found == state.boards().end()) {
            return false;
        }
        const auto strip = found->second.leds.find(pin);
        return strip != found->second.leds.end()
            && std::any_of(strip->second.begin(), strip->second.end(), [](const auto& pixel) {
                   return pixel.second.find_first_not_of('0') != std::string::npos;
               });
    }
    default:
        return false;
    }
}

bool LiveMap::isActiveAt(
    const MachineState& state, const std::string& componentId, double t) const
{
    const auto kind = m_kinds.find(componentId);
    if (kind == m_kinds.end()) {
        return false;
    }
    if (kind->second == model::ComponentKind::LedString) {
        const auto [board, pin] = m_strings.at(componentId);
        for (const auto& [key, channel] : state.channels()) {
            if (key.kind == ChannelKey::Kind::Led && key.board == board && key.pin == pin
                && state.valueAt(key, t).value_or(0) != 0) {
                return true;
            }
        }
        return false;
    }
    const std::optional<ChannelKey> key = channelOf(componentId);
    return key && state.valueAt(*key, t).value_or(0) != 0;
}

std::string LiveMap::ledColorAt(
    const MachineState& state, const std::string& componentId, double t) const
{
    const std::optional<ChannelKey> key = channelOf(componentId);
    if (!key || key->kind != ChannelKey::Kind::Led) {
        return { };
    }
    const uint32_t value = state.valueAt(*key, t).value_or(0);
    if (value == 0) {
        return { };
    }
    char colour[8];
    std::snprintf(colour, sizeof(colour), "%06x", static_cast<unsigned>(value & 0xffffff));
    return colour;
}

std::string LiveMap::ledColor(const MachineState& state, const std::string& componentId) const
{
    const auto led = m_leds.find(componentId);
    if (led == m_leds.end()) {
        return { };
    }
    const auto board = state.boards().find(led->second.board);
    if (board == state.boards().end()) {
        return { };
    }
    const auto strip = board->second.leds.find(led->second.pin);
    if (strip == board->second.leds.end()) {
        return { };
    }
    const auto pixel = strip->second.find(led->second.index);
    if (pixel == strip->second.end() || pixel->second.find_first_not_of('0') == std::string::npos) {
        return { };
    }
    // rrggbb, or wwrrggbb with white: the colour without the white.
    return pixel->second.size() > 6 ? pixel->second.substr(pixel->second.size() - 6)
                                    : pixel->second;
}

std::vector<uint8_t> frameBytes(const Frame& frame)
{
    std::vector<uint8_t> bytes;
    bytes.reserve(frame.hex.size() / 2);
    auto digit = [](char c) {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
            : c >= 'A' && c <= 'F'  ? c - 'A' + 10
                                    : 0;
    };
    for (std::size_t i = 0; i + 1 < frame.hex.size(); i += 2) {
        bytes.push_back(static_cast<uint8_t>(digit(frame.hex[i]) << 4 | digit(frame.hex[i + 1])));
    }
    return bytes;
}

std::pair<std::size_t, std::size_t> framesBetween(
    const std::deque<Frame>& frames, double from, double to)
{
    const auto first = std::lower_bound(frames.begin(), frames.end(), from,
        [](const Frame& f, double t) { return f.start < t; });
    const auto last = std::upper_bound(
        first, frames.end(), to, [](double t, const Frame& f) { return t < f.start; });
    return { static_cast<std::size_t>(first - frames.begin()),
        static_cast<std::size_t>(last - frames.begin()) };
}

BusSummary summarizeBus(const std::deque<Frame>& frames, double from, double to,
    const std::vector<FramesDropped>& dropped)
{
    BusSummary summary;
    summary.from = from;
    summary.to = to;
    for (const FramesDropped& d : dropped) {
        summary.framesMissed += d.t >= from && d.t <= to ? d.count : 0;
    }
    const auto [first, last] = framesBetween(frames, from, to);
    std::map<std::pair<int, std::string>, BusSummary::Kind> kinds;
    double busy = 0;
    // The wire is free from `from` until the first frame.
    double freeSince = from;
    double lastOutputStart = -1;
    double outputEnd = -1;
    double lastBoardEnd = -1;
    double cycleSum = 0;
    double chainSum = 0;
    auto closeChain = [&] {
        if (outputEnd >= 0 && lastBoardEnd > outputEnd) {
            const double us = (lastBoardEnd - outputEnd) * 1e6;
            summary.chainMinUs = summary.chains ? std::min(summary.chainMinUs, us) : us;
            summary.chainMaxUs = std::max(summary.chainMaxUs, us);
            chainSum += us;
            ++summary.chains;
        }
    };
    auto gap = [&](double begin, double end) {
        const double length = end - begin;
        if (length > summary.longestGap) {
            summary.longestGap = length;
            summary.longestGapAt = begin;
        }
        summary.longGaps += length > BusSummary::kLongGap ? 1 : 0;
    };
    for (std::size_t i = first; i < last; ++i) {
        const Frame& f = frames[i];
        ++summary.frames;
        summary.bytes += static_cast<std::size_t>(f.length);
        BusSummary::Kind& kind = kinds[{ f.board, f.type }];
        kind.board = f.board;
        kind.type = f.type;
        ++kind.frames;
        kind.bytes += static_cast<std::size_t>(f.length);
        summary.collisions += f.collision ? 1 : 0;
        summary.noise += !f.collision && f.type == "noise" ? 1 : 0;
        summary.crcErrors += !f.collision && f.type != "noise" && !f.crc ? 1 : 0;
        // What is on the wire, overlaps counted once.
        const double end = std::min(f.start + f.duration, to);
        if (f.start > freeSince) {
            gap(freeSince, f.start);
        }
        busy += std::max(0.0, end - std::max(f.start, freeSince));
        freeSince = std::max(freeSince, end);
        if (f.board < 0 && f.type == "output") {
            closeChain();
            if (lastOutputStart >= 0) {
                const double ms = (f.start - lastOutputStart) * 1e3;
                summary.cycleMinMs = summary.cycles ? std::min(summary.cycleMinMs, ms) : ms;
                summary.cycleMaxMs = std::max(summary.cycleMaxMs, ms);
                cycleSum += ms;
                ++summary.cycles;
            }
            lastOutputStart = f.start;
            outputEnd = f.start + f.duration;
            lastBoardEnd = -1;
        } else if (f.board >= 0) {
            lastBoardEnd = f.start + f.duration;
        }
    }
    closeChain();
    if (to > freeSince) {
        gap(freeSince, to);
    }
    summary.chainAvgUs = summary.chains ? chainSum / static_cast<double>(summary.chains) : 0;
    summary.cycleAvgMs = summary.cycles ? cycleSum / static_cast<double>(summary.cycles) : 0;
    summary.wireLoad = to > from ? busy / (to - from) : 0;
    for (auto& [key, kind] : kinds) {
        summary.kinds.push_back(std::move(kind));
    }
    return summary;
}

namespace {

std::string sender(int board) { return board < 0 ? "host" : std::to_string(board); }

// In double quotes: a JSON string (backslashes), or a CSV field (quotes doubled).
std::string quoted(const std::string& text, bool json)
{
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || (json && c == '\\')) {
            out += json ? '\\' : '"';
        }
        out += c;
    }
    return out + "\"";
}

std::string fixed(double value, int digits)
{
    char text[64];
    std::snprintf(text, sizeof(text), "%.*f", digits, value);
    return text;
}

} // namespace

std::string framesCsv(const std::deque<Frame>& frames, double from, double to)
{
    std::string out = "start_s,duration_us,sender,type,length,crc_ok,collision,next,sequence,"
                      "epoch,flags,info,hex\n";
    const auto [first, last] = framesBetween(frames, from, to);
    for (std::size_t i = first; i < last; ++i) {
        const Frame& f = frames[i];
        out += fixed(f.start, 6) + "," + fixed(f.duration * 1e6, 0) + "," + sender(f.board) + ","
            + f.type + "," + std::to_string(f.length) + "," + (f.crc ? "1" : "0") + ","
            + (f.collision ? "1" : "0") + "," + std::to_string(f.next) + ","
            + std::to_string(f.sequence) + "," + std::to_string(f.epoch) + ","
            + std::to_string(f.flags) + "," + quoted(f.info, false) + "," + f.hex + "\n";
    }
    return out;
}

std::string framesJson(const std::deque<Frame>& frames, double from, double to)
{
    std::string out = "[";
    const auto [first, last] = framesBetween(frames, from, to);
    for (std::size_t i = first; i < last; ++i) {
        const Frame& f = frames[i];
        out += std::string(i == first ? "\n" : ",\n") + "  {\"start\":" + fixed(f.start, 6)
            + ",\"us\":" + fixed(f.duration * 1e6, 0) + ",\"sender\":"
            + (f.board < 0 ? std::string("\"host\"") : std::to_string(f.board))
            + ",\"type\":" + quoted(f.type, true) + ",\"len\":" + std::to_string(f.length)
            + ",\"crc\":" + (f.crc ? "true" : "false")
            + ",\"collision\":" + (f.collision ? "true" : "false")
            + ",\"next\":" + std::to_string(f.next) + ",\"fseq\":" + std::to_string(f.sequence)
            + ",\"epoch\":" + std::to_string(f.epoch) + ",\"flags\":" + std::to_string(f.flags)
            + ",\"info\":" + quoted(f.info, true) + ",\"hex\":" + quoted(f.hex, true) + "}";
    }
    return out + (first < last ? "\n]\n" : "]\n");
}

std::string configTopicName(int topic)
{
    // io-boards src/EventDispatcher/Event.h, CONFIG_TOPIC_*: the topics, then the keys, whose
    // numbers several names share; the topic says which one is meant.
    std::string what;
    switch (topic) {
    case 102:
        what = "platform";
        break;
    case 103:
        what = "LED string";
        break;
    case 104:
        what = "LED segment";
        break;
    case 105:
        what = "LED effect";
        break;
    case 106:
        what = "PWM effect";
        break;
    case 107:
        what = "lamp matrix";
        break;
    case 108:
        what = "lamp";
        break;
    case 109:
        what = "mech";
        break;
    case 112:
        what = "PWM output";
        break;
    case 113:
        what = "coin door switch";
        break;
    case 114:
        what = "game-on solenoid";
        break;
    case 115:
        what = "switch";
        break;
    case 116:
        what = "trigger";
        break;
    case 117:
        what = "tilt switch";
        break;
    case 118:
        what = "GI program";
        break;
    case 119:
        what = "lamp colour";
        break;
    case 120:
        what = "switch matrix";
        break;
    case 121:
        what = "switch chain";
        break;
    default:
        what = "topic " + std::to_string(topic);
        break;
    }
    return what;
}

std::string configKeyName(int topic, int key)
{
    const bool output = topic == 112;
    const bool effect = topic == 105 || topic == 106;
    std::string name;
    switch (key) {
    case 65:
        name = output ? "hold power activation time" : effect ? "duration" : "value";
        break;
    case 66:
        name = effect ? "reverse" : "brightness";
        break;
    case 67:
        name = "colour";
        break;
    case 68:
        name = "stop switch";
        break;
    case 69:
        name = "second stop switch";
        break;
    case 70:
        name = output ? "fast switch" : "frequency";
        break;
    case 71:
        name = "after-glow";
        break;
    case 72:
        name = "hold power";
        break;
    case 76:
        name = "LED number";
        break;
    case 77:
        name = output      ? "min pulse time"
            : topic == 115 ? "debounce time"
            : effect       ? "from"
                           : "min intensity";
        break;
    case 78:
        name = "number";
        break;
    case 79:
        name = topic == 103 ? "LED count" : "rows";
        break;
    case 80:
        name = "port";
        break;
    case 83:
        name = effect ? "speed" : "source";
        break;
    case 84:
        name = output ? "max pulse time" : effect ? "to" : "max intensity";
        break;
    case 85:
        name = "light up";
        break;
    case 86:
        name = "active low";
        break;
    case 87:
        name = "power";
        break;
    case 88:
        name = "next board";
        break;
    case 89:
        name = effect ? "effect" : "type";
        break;
    case 90:
        name = "mode";
        break;
    case 91:
        name = "priority";
        break;
    case 92:
        name = "repeat";
        break;
    case 93:
        name = "switch reply delay";
        break;
    case 94:
        name = "options";
        break;
    case 95:
        name = "second colour";
        break;
    case 96:
        name = "third colour";
        break;
    case 97:
        name = "ignore game-on";
        break;
    case 98:
        name = "switch idle refresh";
        break;
    case 99:
        name = "end";
        break;
    case 102:
        name = "platform";
        break;
    case 100:
        name = "board flipper";
        break;
    case 101:
        name = "cool down time";
        break;
    default:
        name = "key " + std::to_string(key);
        break;
    }
    return name;
}

std::string configSetting(int topic, int index, int key, uint32_t value)
{
    return configTopicName(topic) + " " + std::to_string(index) + ", " + configKeyName(topic, key)
        + " " + std::to_string(value);
}

namespace {

// Collisions after a late answer: in the 100 ms before, a sender held the token for more than
// 5 ms before it answered. Real boards answer within a millisecond; a simulated board (or the
// host) that long is a program the computer held up. Then the host's timeout and the late
// answer meet on the wire. Returns how many such collisions, of how many, and the longest wait.
struct LateCollisions {
    int late = 0;
    int all = 0;
    double longestMs = 0;
};
LateCollisions lateCollisions(const MachineState& state)
{
    constexpr double kLate = 0.005;
    constexpr double kBefore = 0.1;
    LateCollisions out;
    const std::deque<Frame>& frames = state.frames();
    for (std::size_t i = 0; i < frames.size(); ++i) {
        if (!frames[i].collision) {
            continue;
        }
        // One collision: both senders' frames are marked; count the first.
        if (i > 0 && frames[i - 1].collision && frames[i].start - frames[i - 1].start < 0.01) {
            continue;
        }
        ++out.all;
        double longest = 0;
        for (std::size_t j = i; j-- > 0;) {
            const Frame& f = frames[j + 1];
            const Frame& before = frames[j];
            if (frames[i].start - before.start > kBefore) {
                break;
            }
            // Only while somebody held the token: the host's pause between cycles is meant.
            if (!before.collision && before.crc && before.next >= 0) {
                longest = std::max(longest, f.start - (before.start + before.duration));
            }
        }
        if (longest > kLate) {
            ++out.late;
            out.longestMs = std::max(out.longestMs, longest * 1000);
        }
    }
    return out;
}

} // namespace

std::vector<validate::Issue> runIssues(const MachineState& state, const LiveMap& map)
{
    const LateCollisions late = lateCollisions(state);
    // Every collision came after a late answer: the computer, not the bus. Then one finding says
    // so, instead of every board's damaged frames.
    const bool onlyLate = late.all > 0 && late.late == late.all;
    std::vector<validate::Issue> issues;
    auto add = [&](std::string componentId, text::Message message) {
        issues.push_back({ validate::Severity::Warning, std::move(componentId), { },
            text::render(message), 0, std::move(message) });
    };
    auto first = [](const std::vector<std::string>& ids) {
        return ids.empty() ? std::string() : ids.front();
    };
    for (const Event& f : state.findings()) {
        const std::string id = first(map.componentsOf(f));
        if (f.what == "switchNotWired") {
            add(id,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Virtual machine: switch %1 was pressed, "
                                  "but no board serves it"),
                    std::to_string(f.number)));
        } else if (f.what == "outputStaysOn") {
            add(id,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Virtual machine: output %1 on board %2 stayed "
                                  "on at full power for more than a second: "
                                  "nothing bounds it (maxPulseTime), or the game "
                                  "held it"),
                    std::to_string(f.number), std::to_string(f.board)));
        } else if (f.what == "configRefused") {
            add(id,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Virtual machine: board %1 refused a setting "
                                  "it cannot do: %2"),
                    std::to_string(f.board), configSetting(f.topic, f.topicIndex, f.key, f.value)));
        } else if (f.what == "boardError") {
            add(id,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Virtual machine: board %1 raised an error: it "
                                  "could not set up what it was configured with "
                                  "(last: %2)"),
                    std::to_string(f.board), configSetting(f.topic, f.topicIndex, f.key, f.value)));
        } else if (f.what == "frameDamaged" && !onlyLate) {
            add(id,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Virtual machine: board %1 received damaged frames (a bad "
                                  "CRC): two senders on the bus at once. Every board hears "
                                  "the same frame, so all of them say so"),
                    std::to_string(f.board)));
        } else if (f.what == "uartOverflow") {
            add(id,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Virtual machine: board %1 lost bytes on the "
                                  "bus"),
                    std::to_string(f.board)));
        } else if (f.what == "boardCrashed") {
            add(id,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Virtual machine: the firmware of board %1 "
                                  "crashed"),
                    std::to_string(f.board)));
        }
    }
    // Two senders at once: the host started a frame while a board was still answering. On a
    // cabinet a timing fault; in the simulator also a board program answering late because the
    // computer is busy.
    if (onlyLate) {
        add(std::string(),
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                              "Virtual machine: %1 collision(s) on the bus, each after the "
                              "simulator answered late (up to %2 ms, where a board answers "
                              "within one): the computer held the simulator up. Not a fault "
                              "of the bus or the boards"),
                std::to_string(late.all), std::to_string(static_cast<int>(late.longestMs))));
    } else if (state.bus().collisions > 0) {
        add(std::string(),
            text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                              "Virtual machine: %1 collision(s) on the bus: the host sent "
                              "while a board was still answering. In the simulator a busy "
                              "computer can delay a board's answer"),
                std::to_string(state.bus().collisions)));
    }
    // A fast switch fires its coil on the coil's board, without the host: the switch has to be
    // an input of that same board.
    for (const auto& [address, board] : state.boards()) {
        for (const WiredOutput& output : board.outputs) {
            if (output.fastSwitch == 0
                || std::find(board.switches.begin(), board.switches.end(), output.fastSwitch)
                    != board.switches.end()) {
                continue;
            }
            add(map.outputComponent(address, output.pin),
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Virtual machine: output %1 on board %2 has fast "
                                  "switch %3, which is not an input of that board: "
                                  "it never fires"),
                    std::to_string(output.number), std::to_string(address),
                    std::to_string(output.fastSwitch)));
        }
    }
    return issues;
}

} // namespace ppucconfig::sim
