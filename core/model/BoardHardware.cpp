#include "model/BoardHardware.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>

#include "model/Schema.h"

namespace ppucconfig::model {

using value::Value;

namespace {

// From the KiCad files of github.com/PPUC/Hardware_<type> (main, December 2026): the outline is
// the one gr_rect on Edge.Cuts; the jumpers from the footprints and their nets (JPn with the
// 120R between A and B; on an IO_16_8_1, JP1 to R3 at 5 V and JP3 to B: the bias). The
// IO_16_8_1's README says so too: "short JP2 at the end of the RS485 bus", "short JP1 and JP3
// exactly once at any point of the RS485 bus".
constexpr std::array<BoardHardware, 4> kHardware = {{
    {"IO_16_8_1", "https://github.com/PPUC/Hardware_IO_16_8_1", 100.0, 100.0, "JP2", "JP1, JP3"},
    {"IO_16x8_matrix", "https://github.com/PPUC/Hardware_IO_16x8_matrix", 97.6, 67.3, "JP1", ""},
    {"Out_8x10", "https://github.com/PPUC/Hardware_Out_8x10", 97.6, 67.3, "JP1", ""},
    {"Opto_16", "https://github.com/PPUC/Hardware_Opto_16", 99.7, 67.3, "JP1", ""},
}};

std::string number(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.4f", value);
    std::string result = text;
    while (!result.empty() && result.back() == '0') {
        result.pop_back();
    }
    if (!result.empty() && result.back() == '.') {
        result.pop_back();
    }
    return result.empty() ? "0" : result;
}

std::optional<double> numberAt(const Value& fields, std::string_view path)
{
    const Value* value = fieldAt(fields, path);
    return value && value->isScalar() ? value->toDouble() : std::nullopt;
}

text::Message boardName(const Component& board)
{
    const std::string description = textField(board.fields, "description");
    return description.empty()
               ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "board %1"),
                               intField(board.fields, "number"))
               : text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "board %1 (%2)"),
                               intField(board.fields, "number"), description);
}

bool isRealBoard(const Component& board)
{
    const Value* isVirtual = board.fields.find("virtual");
    return isEnabled(board.fields) && !(isVirtual && isVirtual->toBool().value_or(false));
}

} // namespace

const BoardHardware* boardHardware(std::string_view type)
{
    for (const BoardHardware& hardware : kHardware) {
        if (hardware.type == type) {
            return &hardware;
        }
    }
    return nullptr;
}

BoardMount boardMount(const Component& board)
{
    const std::string mount = textField(board.fields, "mount");
    if (mount == "playfield") {
        return BoardMount::Playfield;
    }
    if (mount == "cabinet") {
        return BoardMount::Cabinet;
    }
    if (mount == "backbox") {
        return BoardMount::Backbox;
    }
    return BoardMount::Unknown;
}

BoardMount suggestedMount(const Component& board)
{
    std::string name = textField(board.fields, "description");
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto has = [&name](std::initializer_list<const char*> words) {
        return std::any_of(words.begin(), words.end(),
                           [&name](const char* word) { return name.find(word) != std::string::npos; });
    };
    if (has({"playfield", "spielfeld"})) {
        return BoardMount::Playfield;
    }
    if (has({"cabinet", "kabinett", "gehäuse"})) {
        return BoardMount::Cabinet;
    }
    if (has({"backbox", "head", "kopf"})) {
        return BoardMount::Backbox;
    }
    return BoardMount::Unknown;
}

std::string_view mountValue(BoardMount mount)
{
    switch (mount) {
    case BoardMount::Playfield:
        return "playfield";
    case BoardMount::Cabinet:
        return "cabinet";
    case BoardMount::Backbox:
        return "backbox";
    case BoardMount::Unknown:
        break;
    }
    return {};
}

std::optional<int> busPosition(const Component& board)
{
    const Value* value = board.fields.find("busPosition");
    if (!value || !value->isScalar()) {
        return std::nullopt;
    }
    const std::optional<int64_t> position = value->toInteger();
    if (!position || *position < 1) {
        return std::nullopt;
    }
    return static_cast<int>(*position);
}

std::optional<UndersidePlacement> placementAt(const Value& fields, std::string_view key)
{
    const Value* value = fieldAt(fields, key);
    if (!value || !value->isMap()) {
        return std::nullopt;
    }
    const std::optional<double> x = numberAt(*value, "x");
    const std::optional<double> y = numberAt(*value, "y");
    if (!x || !y) {
        return std::nullopt;
    }
    return UndersidePlacement{*x, *y, numberAt(*value, "rotation").value_or(0)};
}

std::optional<UndersidePlacement> undersidePlacement(const Component& board)
{
    return placementAt(board.fields, "underside");
}

Value undersideValue(const UndersidePlacement& placement)
{
    Value value = Value::map();
    value.set("x", Value::plain(number(placement.x)));
    value.set("y", Value::plain(number(placement.y)));
    // Whole degrees, 0 up to 360.
    double rotation = std::fmod(std::round(placement.rotation), 360.0);
    if (rotation < 0) {
        rotation += 360.0;
    }
    value.set("rotation", Value::integer(static_cast<int64_t>(rotation)));
    return value;
}

PlayfieldSize playfieldSize(const Game& game)
{
    const std::optional<double> width = numberAt(game.game().fields, "playfieldSize.width");
    const std::optional<double> length = numberAt(game.game().fields, "playfieldSize.length");
    if (width && length && *width > 0 && *length > 0) {
        return {*width, *length, false};
    }
    return {width && *width > 0 ? *width : kWpcPlayfieldWidthMm,
            length && *length > 0 ? *length : kWpcPlayfieldLengthMm, !width && !length};
}

AreaSize areaSize(const Game& game, BoardMount mount)
{
    auto sized = [&game](const char* widthKey, const char* heightKey, double width, double height) {
        const std::optional<double> w = numberAt(game.game().fields, widthKey);
        const std::optional<double> h = numberAt(game.game().fields, heightKey);
        return AreaSize{w && *w > 0 ? *w : width, h && *h > 0 ? *h : height,
                        !(w && *w > 0) && !(h && *h > 0)};
    };
    switch (mount) {
    case BoardMount::Cabinet:
        return sized("cabinetSize.width", "cabinetSize.length", kCabinetWidthMm, kCabinetLengthMm);
    case BoardMount::Backbox:
        return sized("backboxSize.width", "backboxSize.height", kBackboxWidthMm, kBackboxHeightMm);
    case BoardMount::Playfield:
    case BoardMount::Unknown:
        break;
    }
    const PlayfieldSize size = playfieldSize(game);
    return {size.widthMm, size.lengthMm, size.standard};
}

std::vector<std::pair<double, double>> outlineIn(const Game& game, BoardMount mount, double width,
                                                 double height, const UndersidePlacement& at)
{
    const AreaSize size = areaSize(game, mount);
    const double angle = at.rotation * 3.14159265358979323846 / 180.0;
    // As seen, x to the right and y up (to the back, to the top); the KiCad top edge first.
    const std::array<std::pair<double, double>, 4> corners = {
        {{-width / 2, height / 2}, {width / 2, height / 2}, {width / 2, -height / 2},
         {-width / 2, -height / 2}}};
    // Under the playfield it is seen from below, while its positions are from above: x mirrored.
    const double side = mount == BoardMount::Cabinet || mount == BoardMount::Backbox ? 1.0 : -1.0;
    std::vector<std::pair<double, double>> outline;
    for (const auto& [cx, cy] : corners) {
        const double across = cx * std::cos(angle) - cy * std::sin(angle);
        const double up = cx * std::sin(angle) + cy * std::cos(angle);
        outline.emplace_back(at.x + side * across / size.widthMm, at.y + up / size.heightMm);
    }
    return outline;
}

std::vector<std::pair<double, double>> boardOutline(const Game& game, const Component& board,
                                                     const UndersidePlacement& at)
{
    const BoardHardware* hardware = boardHardware(textField(board.fields, "type"));
    // A type the tool does not know: an IO_16_8_1's size.
    return outlineIn(game, boardMount(board), hardware ? hardware->widthMm : 100.0,
                     hardware ? hardware->heightMm : 100.0, at);
}

BusMaster busMaster(const Game& game)
{
    const Value* value = fieldAt(game.game().fields, "rs485.master");
    const std::string master = value && value->isScalar() ? value->text() : std::string();
    if (master == "cpu") {
        return BusMaster::Cpu;
    }
    if (master == "usb") {
        return BusMaster::Usb;
    }
    return BusMaster::Unknown;
}

MasterMount masterMount(const Game& game)
{
    const Value* value = fieldAt(game.game().fields, "rs485.masterMount");
    const std::string mount = value && value->isScalar() ? value->text() : std::string();
    if (mount == "playfield") {
        return MasterMount::Playfield;
    }
    if (mount == "cabinet") {
        return MasterMount::Cabinet;
    }
    if (mount == "backbox") {
        return MasterMount::Backbox;
    }
    if (mount == "outside") {
        return MasterMount::Outside;
    }
    return MasterMount::Unknown;
}

BoardMount masterArea(const Game& game)
{
    switch (masterMount(game)) {
    case MasterMount::Playfield:
        return BoardMount::Playfield;
    case MasterMount::Cabinet:
        return BoardMount::Cabinet;
    case MasterMount::Backbox:
        return BoardMount::Backbox;
    case MasterMount::Outside:
    case MasterMount::Unknown:
        break;
    }
    return BoardMount::Unknown;
}

std::optional<UndersidePlacement> masterPlacement(const Game& game)
{
    return placementAt(game.game().fields, "rs485.masterPlace");
}

std::pair<double, double> masterSizeMm(BusMaster master)
{
    return master == BusMaster::Usb ? std::pair{60.0, 25.0} : std::pair{100.0, 70.0};
}

std::vector<std::pair<double, double>> busRoute(const Game& game, const std::string& from,
                                                const std::string& to)
{
    std::vector<std::pair<double, double>> corners;
    const Value* route = fieldAt(game.game().fields, "rs485.route");
    if (!route || !route->isList()) {
        return corners;
    }
    for (const Value& entry : route->items()) {
        const Value* a = entry.find("from");
        const Value* b = entry.find("to");
        const Value* points = entry.find("points");
        if (!a || !b || a->text() != from || b->text() != to || !points || !points->isList()) {
            continue;
        }
        for (const Value& point : points->items()) {
            const std::optional<double> x = numberAt(point, "x");
            const std::optional<double> y = numberAt(point, "y");
            if (x && y) {
                corners.emplace_back(*x, *y);
            }
        }
        break;
    }
    return corners;
}

std::optional<Value> withBusRoute(const Game& game, const std::string& from, const std::string& to,
                                  const std::vector<std::pair<double, double>>& corners)
{
    Value route = Value::list();
    if (const Value* was = fieldAt(game.game().fields, "rs485.route"); was && was->isList()) {
        for (const Value& entry : was->items()) {
            const Value* a = entry.find("from");
            const Value* b = entry.find("to");
            if (a && b && a->text() == from && b->text() == to) {
                continue;
            }
            route.push(entry);
        }
    }
    if (!corners.empty()) {
        Value entry = Value::map();
        entry.set("from", Value::string(from));
        entry.set("to", Value::string(to));
        Value points = Value::list();
        for (const auto& [x, y] : corners) {
            Value point = Value::map();
            point.set("x", Value::plain(number(std::round(x * 10) / 10)));
            point.set("y", Value::plain(number(std::round(y * 10) / 10)));
            points.push(std::move(point));
        }
        entry.set("points", std::move(points));
        route.push(std::move(entry));
    }
    if (route.items().empty()) {
        return std::nullopt;
    }
    return route;
}

std::vector<const Component*> busChain(const Game& game)
{
    std::vector<const Component*> chain;
    for (const Component* board : game.ofKind(ComponentKind::Board)) {
        if (isRealBoard(*board) && busPosition(*board)) {
            chain.push_back(board);
        }
    }
    std::stable_sort(chain.begin(), chain.end(), [](const Component* a, const Component* b) {
        return *busPosition(*a) < *busPosition(*b);
    });
    return chain;
}

std::vector<BusNote> busNotes(const Game& game)
{
    std::vector<BusNote> notes;
    const std::vector<const Component*> chain = busChain(game);
    std::vector<text::Message> missing;
    for (const Component* board : game.ofKind(ComponentKind::Board)) {
        if (isRealBoard(*board) && !busPosition(*board)) {
            missing.push_back(boardName(*board));
        }
    }
    if (chain.empty()) {
        if (!missing.empty()) {
            notes.push_back({nullptr,
                             text::message(QT_TRANSLATE_NOOP(
                                 "ppucconfig::core",
                                 "No board has a place on the RS485 bus yet. Set each board's "
                                 "bus position, in the order the cable runs, to see which "
                                 "jumpers to set."))});
        }
        return notes;
    }
    if (!missing.empty()) {
        notes.push_back(
            {nullptr,
             text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                             "Not on the RS485 bus yet: %1. Set their bus "
                                             "position."),
                           text::andList(missing)),
             true});
    }
    std::map<int, std::vector<text::Message>> byPosition;
    for (const Component* board : chain) {
        byPosition[*busPosition(*board)].push_back(boardName(*board));
    }
    for (const auto& [position, names] : byPosition) {
        if (names.size() > 1) {
            notes.push_back({nullptr,
                             text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                             "The same bus position %1: %2. A "
                                                             "bus has one board at each place."),
                                           position, text::andList(names)),
                             true});
        }
    }

    const BusMaster master = busMaster(game);
    const Value* adapter = fieldAt(game.game().fields, "rs485.adapterResistors");
    const std::string resistors = adapter && adapter->isScalar() ? adapter->text() : std::string();
    const bool usb = master == BusMaster::Usb;
    const bool startUnterminated = usb && resistors != "termination";
    const bool unbiased = usb && resistors != "bias";
    const Component* first = chain.front();
    const Component* last = chain.back();

    switch (master) {
    case BusMaster::Cpu:
        notes.push_back({nullptr, text::message(QT_TRANSLATE_NOOP(
                                      "ppucconfig::core",
                                      "The PPUC/CPU starts the bus: it terminates and biases "
                                      "it. Only the last board terminates the other end."))});
        break;
    case BusMaster::Usb:
        if (!startUnterminated) {
            notes.push_back({nullptr, text::message(QT_TRANSLATE_NOOP(
                                          "ppucconfig::core",
                                          "The USB-RS485 adapter terminates the start of the "
                                          "bus."))});
        } else if (first == last) {
            notes.push_back({nullptr,
                             text::message(QT_TRANSLATE_NOOP(
                                 "ppucconfig::core",
                                 "The USB-RS485 adapter does not terminate the bus, and its one "
                                 "board terminates the other end: put a 120 Ohm resistor "
                                 "across A and B at the adapter.")),
                             true});
        }
        if (!unbiased) {
            notes.push_back({nullptr, text::message(QT_TRANSLATE_NOOP(
                                          "ppucconfig::core",
                                          "The USB-RS485 adapter biases the bus."))});
        }
        break;
    case BusMaster::Unknown:
        notes.push_back({nullptr,
                         text::message(QT_TRANSLATE_NOOP(
                             "ppucconfig::core",
                             "Set the bus master on the machine's Wiring page, the PPUC/CPU or "
                             "a USB-RS485 adapter: it decides which jumpers start the bus.")),
                         true});
        break;
    }

    // The board that biases the bus when the adapter does not: the first that can.
    const Component* biasing = nullptr;
    if (unbiased) {
        for (const Component* board : chain) {
            const BoardHardware* hardware = boardHardware(textField(board->fields, "type"));
            if (hardware && !hardware->biasJumpers.empty()) {
                biasing = board;
                break;
            }
        }
        if (!biasing) {
            notes.push_back({nullptr,
                             text::message(QT_TRANSLATE_NOOP(
                                 "ppucconfig::core",
                                 "Neither the USB-RS485 adapter nor a board on the bus biases "
                                 "it: use an adapter with bias resistors, or put an IO_16_8_1 "
                                 "on the bus and close its bias jumpers.")),
                             true});
        }
    }

    for (const Component* board : chain) {
        const BoardHardware* hardware = boardHardware(textField(board->fields, "type"));
        const text::Message termination =
            hardware ? text::literal(std::string(hardware->terminationJumper))
                     : text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                       "its termination jumper"));
        if (board == last) {
            notes.push_back({board,
                             text::message(QT_TRANSLATE_NOOP(
                                               "ppucconfig::core",
                                               "Last board on the RS485 bus: close %1, the "
                                               "termination (120 Ohm)."),
                                           termination),
                             true});
        } else if (board == first && startUnterminated) {
            notes.push_back({board,
                             text::message(QT_TRANSLATE_NOOP(
                                               "ppucconfig::core",
                                               "First board after the USB-RS485 adapter, which "
                                               "does not terminate the bus: close %1 here, and "
                                               "keep the cable from the adapter short."),
                                           termination),
                             true});
        } else {
            notes.push_back({board,
                             text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                             "Not the last board on the RS485 "
                                                             "bus: leave %1 open."),
                                           termination)});
        }
        if (!hardware || hardware->biasJumpers.empty()) {
            continue;
        }
        const text::Message bias = text::literal(std::string(hardware->biasJumpers));
        if (board == biasing) {
            notes.push_back({board,
                             text::message(QT_TRANSLATE_NOOP(
                                               "ppucconfig::core",
                                               "Close %1 on this board and on no other: the "
                                               "USB-RS485 adapter does not bias the bus."),
                                           bias),
                             true});
        } else if (master == BusMaster::Cpu) {
            notes.push_back({board, text::message(QT_TRANSLATE_NOOP(
                                                      "ppucconfig::core",
                                                      "Leave %1 open: the PPUC/CPU biases the "
                                                      "bus."),
                                                  bias)});
        } else if (usb && !unbiased) {
            notes.push_back({board, text::message(QT_TRANSLATE_NOOP(
                                                      "ppucconfig::core",
                                                      "Leave %1 open: the USB-RS485 adapter "
                                                      "biases the bus."),
                                                  bias)});
        } else if (biasing) {
            notes.push_back({board,
                             text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                             "Leave %1 open: %2 biases the bus."),
                                           bias, boardName(*biasing))});
        }
    }
    return notes;
}

} // namespace ppucconfig::model
