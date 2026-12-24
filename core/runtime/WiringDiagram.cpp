#include "runtime/WiringDiagram.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>

#include "model/BoardHardware.h"
#include "model/BoardTypes.h"
#include "model/Lamps.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

namespace ppucconfig::runtime {

using model::Component;
using model::ComponentKind;
using value::Value;

namespace {

using Item = DiagramItem;

// The sheets are A3 landscape wide; a sheet grows down as far as its board needs.
constexpr double kSheetWidth = 420;
constexpr double kMargin = 12;
constexpr double kRow = 7;
constexpr const char* kInk = "#1a1a1a";
constexpr const char* kGrey = "#8c8c8c";
constexpr const char* kWarn = "#b3261e";
constexpr const char* kGround = "#1a1a1a";
constexpr const char* kSupply = "#b3261e";

// The color names wiring manuals use, abbreviated (Williams, Bally, Stern) and written out.
const std::map<std::string, std::string>& colorNames()
{
    static const std::map<std::string, std::string> names = {
        {"blk", "#1a1a1a"}, {"black", "#1a1a1a"},  {"bk", "#1a1a1a"},
        {"brn", "#7a4a1e"}, {"brown", "#7a4a1e"},  {"br", "#7a4a1e"},
        {"red", "#d0201a"}, {"rd", "#d0201a"},
        {"org", "#f08a00"}, {"orn", "#f08a00"},    {"orange", "#f08a00"}, {"or", "#f08a00"},
        {"yel", "#f2d300"}, {"yellow", "#f2d300"}, {"ye", "#f2d300"},     {"yl", "#f2d300"},
        {"grn", "#1f9a3a"}, {"green", "#1f9a3a"},  {"gn", "#1f9a3a"},
        {"blu", "#1f5fd0"}, {"blue", "#1f5fd0"},   {"bl", "#1f5fd0"},
        {"vio", "#7b3fb5"}, {"violet", "#7b3fb5"}, {"pur", "#7b3fb5"},    {"purple", "#7b3fb5"},
        {"vi", "#7b3fb5"},  {"gry", "#8c8c8c"},    {"gra", "#8c8c8c"},    {"grey", "#8c8c8c"},
        {"gray", "#8c8c8c"}, {"gy", "#8c8c8c"},
        {"wht", "#ffffff"}, {"white", "#ffffff"},  {"wh", "#ffffff"},
        {"pnk", "#f29ac0"}, {"pink", "#f29ac0"},   {"tan", "#d2b48c"},
    };
    return names;
}

std::string trim(const std::string& text)
{
    const std::size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return {};
    }
    return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

// One line, at most so many characters (UTF-8 kept whole).
std::string shortText(const std::string& text, std::size_t most)
{
    std::string line = trim(text);
    std::replace(line.begin(), line.end(), '\n', ' ');
    std::replace(line.begin(), line.end(), '\r', ' ');
    if (line.size() <= most) {
        return line;
    }
    std::size_t cut = most - 1;
    while (cut > 0 && (static_cast<unsigned char>(line[cut]) & 0xC0) == 0x80) {
        --cut;
    }
    return trim(line.substr(0, cut)) + "…";
}

int64_t number(const Value& value, const char* key, int64_t fallback = 0)
{
    return model::intField(value, key, fallback);
}

std::string text(const Value& value, const char* key)
{
    return model::textField(value, key);
}

bool flag(const Value& value, const char* key)
{
    const Value* found = value.find(key);
    return found && found->toBool().value_or(false);
}

const std::vector<Value>& listOf(const Value& document, const char* key)
{
    static const std::vector<Value> none;
    const Value* list = document.find(key);
    return list && list->isList() ? list->items() : none;
}

std::string mm(double value)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.2f", value);
    std::string result = buffer;
    while (result.back() == '0') {
        result.pop_back();
    }
    if (result.back() == '.') {
        result.pop_back();
    }
    return result;
}

std::string xml(const std::string& text)
{
    std::string result;
    for (const char c : text) {
        switch (c) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += "&quot;"; break;
        default: result += c;
        }
    }
    return result;
}

// A device of the project behind a line of io-boards.yaml: its ID and its two cable colors.
struct Device {
    std::string id;
    std::string wire0;
    std::string wire1;
};

class Sheets {
public:
    Sheets(const model::Game& game, Value document)
        : m_game(game)
        , m_yaml(std::move(document))
    {
        for (const Component* board : m_game.ofKind(ComponentKind::Board)) {
            m_boards[model::intField(board->fields, "number")] = board;
        }
        auto colors = [](const Component& device) {
            Device result{device.id, {}, {}};
            const Value* list = device.fields.find("cableColors");
            if (list && list->isList()) {
                if (!list->items().empty()) {
                    result.wire0 = trim(list->items()[0].text());
                }
                if (list->items().size() > 1) {
                    result.wire1 = trim(list->items()[1].text());
                }
            }
            return result;
        };
        for (const ComponentKind kind : {ComponentKind::Switch, ComponentKind::Output}) {
            for (const Component* device : m_game.ofKind(kind)) {
                const Value* boardId = device->fields.find("board");
                const Component* board =
                    boardId && boardId->isString() ? m_game.find(boardId->text()) : nullptr;
                if (board && device->fields.find("port")) {
                    m_devices[{kind == ComponentKind::Switch,
                               model::intField(board->fields, "number"),
                               model::intField(device->fields, "port")}] = colors(*device);
                }
            }
        }
        for (const Component* device : m_game.ofKind(ComponentKind::MatrixSwitch)) {
            m_matrixSwitches[model::intField(device->fields, "port")] = colors(*device);
        }
        for (const Component* matrix : m_game.ofKind(ComponentKind::SwitchMatrix)) {
            m_switchMatrixId = matrix->id;
        }
        for (const Component* matrix : m_game.ofKind(ComponentKind::LampMatrix)) {
            m_lampMatrixId = matrix->id;
        }
        for (const Component* string : m_game.ofKind(ComponentKind::LedString)) {
            m_ledStrings[model::textField(string->fields, "description")] = string->id;
        }
        // The LEDs by their place in a string, for the live view to light them. Several on one
        // place: the first names it.
        for (const Component* led : m_game.ofKind(ComponentKind::Led)) {
            m_leds.emplace(std::pair{model::textField(led->fields, "string"),
                                     model::intField(led->fields, "ledNumber", -1)},
                           led->id);
        }
    }

    std::vector<DiagramSheet> draw(std::string subtitle)
    {
        subtitle += "Platform: " + text(m_yaml, "platform");
        std::vector<DiagramSheet> sheets;
        sheets.push_back(overview(subtitle));
        for (const Value& board : listOf(m_yaml, "boards")) {
            if (!flag(board, "virtual")) {
                sheets.push_back(boardSheet(board, subtitle));
            }
        }
        if (!listOf(m_yaml, "cpuLedStripes").empty()) {
            sheets.push_back(cpuSheet(subtitle));
        }
        return sheets;
    }

private:
    // --- Shapes ---

    static Item line(double x1, double y1, double x2, double y2, const std::string& stroke = kInk,
                     double width = 0.3, bool dashed = false)
    {
        Item item;
        item.kind = Item::Kind::Line;
        item.x1 = x1;
        item.y1 = y1;
        item.x2 = x2;
        item.y2 = y2;
        item.stroke = stroke;
        item.width = width;
        item.dashed = dashed;
        return item;
    }

    static Item rect(double x1, double y1, double x2, double y2, const std::string& fill = "#ffffff",
                     const std::string& stroke = kInk, double width = 0.3)
    {
        Item item = line(x1, y1, x2, y2, stroke, width);
        item.kind = Item::Kind::Rect;
        item.fill = fill;
        return item;
    }

    static Item circle(double x, double y, double radius, const std::string& fill = kInk)
    {
        Item item = line(x, y, radius, 0, kInk, 0.2);
        item.kind = Item::Kind::Circle;
        item.fill = fill;
        return item;
    }

    static Item label(double x, double y, const std::string& content, double size = 3,
                      Item::Anchor anchor = Item::Anchor::Start, bool bold = false,
                      const std::string& color = kInk)
    {
        Item item;
        item.kind = Item::Kind::Text;
        item.x1 = x;
        item.y1 = y;
        item.text = content;
        item.size = size;
        item.anchor = anchor;
        item.bold = bold;
        item.stroke = color;
        item.width = 0;
        return item;
    }

    // A wire in its colors with its name above it; a wire without a known color is drawn grey
    // and dashed, with a blank to write the color on.
    static void wire(DiagramSheet& sheet, double x1, double x2, double y, const std::string& name,
                     const std::string& componentId = {}, int index = -1)
    {
        Item item = line(x1, y, x2, y);
        item.kind = Item::Kind::Wire;
        item.color = wireColor(name);
        item.width = 1.1;
        item.componentId = componentId;
        item.wire = index;
        sheet.items.push_back(item);
        if (componentId.empty() && name.empty()) {
            return;
        }
        Item caption = label((x1 + x2) / 2, y - 1.3, item.color.known || !name.empty() ? name : "________",
                             2.4, Item::Anchor::Middle, false, item.color.known ? kInk : kGrey);
        caption.componentId = componentId;
        caption.wire = index;
        sheet.items.push_back(caption);
    }

    // --- The overview: master, bus, power ---

    DiagramSheet overview(const std::string& subtitle)
    {
        DiagramSheet sheet;
        sheet.title = "Wiring overview";
        sheet.width = kSheetWidth;
        auto& items = sheet.items;
        items.push_back(label(kMargin, 14, "Wiring: " + m_game.title(), 6, Item::Anchor::Start, true));
        items.push_back(label(kMargin, 20, subtitle, 3.2, Item::Anchor::Start, false, kGrey));

        // The bus master at the top, the boards on the bus below it in the cable's order, the
        // trunk on their left (A, B, GND), the power on their right.
        const double boxLeft = 120;
        const double boxRight = 250;
        const double trunk[3] = {96, 101, 106};
        const char* trunkNames[3] = {"A", "B", "GND"};
        double y = 32;
        std::string master;
        std::string masterNote;
        switch (model::busMaster(m_game)) {
        case model::BusMaster::Cpu:
            master = "PPUC/CPU";
            masterNote = "starts the bus: termination and bias on board";
            break;
        case model::BusMaster::Usb: {
            master = "USB-RS485 adapter";
            const std::string resistors = model::textField(m_game.game().fields, "rs485.adapterResistors");
            masterNote = resistors.empty() ? "resistors on the adapter: not set" : "resistors on the adapter: " + resistors;
            break;
        }
        default:
            master = "Bus master (not set)";
            masterNote = "set the RS485 bus master on the Wiring page";
        }
        switch (model::masterMount(m_game)) {
        case model::MasterMount::Playfield: master += ", under the playfield"; break;
        case model::MasterMount::Cabinet: master += ", in the cabinet"; break;
        case model::MasterMount::Backbox: master += ", in the backbox"; break;
        case model::MasterMount::Outside: master += ", outside the machine"; break;
        default: break;
        }
        items.push_back(rect(boxLeft, y, boxRight, y + 18, "#eef3fb"));
        items.push_back(label(boxLeft + 3, y + 7, master, 4, Item::Anchor::Start, true));
        items.push_back(label(boxLeft + 3, y + 13, masterNote, 2.8));
        const double masterY = y + 9;
        y += 30;

        std::vector<const Component*> chain = model::busChain(m_game);
        std::set<const Component*> onBus(chain.begin(), chain.end());
        double lastStub = masterY;
        double lastPower = 50;
        auto boardBox = [&](const Component& board, double top, bool bus) {
            const int64_t n = model::intField(board.fields, "number");
            const std::string type = model::textField(board.fields, "type");
            items.push_back(rect(boxLeft, top, boxRight, top + 30, "#ffffff"));
            Item name = label(boxLeft + 3, top + 6,
                              "Board " + std::to_string(n) + ": " +
                                  shortText(model::textField(board.fields, "description"), 40),
                              3.6, Item::Anchor::Start, true);
            name.componentId = board.id;
            items.push_back(name);
            std::string where;
            switch (model::boardMount(board)) {
            case model::BoardMount::Playfield: where = "under the playfield"; break;
            case model::BoardMount::Cabinet: where = "in the cabinet"; break;
            case model::BoardMount::Backbox: where = "in the backbox"; break;
            default: where = "built in: not set";
            }
            std::string place;
            if (const std::optional<int> position = model::busPosition(board)) {
                place = ", place " + std::to_string(*position) + " on the bus";
            }
            items.push_back(label(boxLeft + 3, top + 11.5,
                                  (type.empty() ? std::string("IO_16_8_1") : type) + ", " + where + place, 2.8));
            items.push_back(label(boxLeft + 3, top + 16.5, "ADDRESS " + addressText(type, n), 2.8));
            double noteY = top + 21.5;
            for (const model::BusNote& note : m_notes) {
                if (note.board == &board && noteY < top + 29) {
                    items.push_back(label(boxLeft + 3, noteY, shortText(text::render(note.text), 78), 2.6,
                                          Item::Anchor::Start, note.important,
                                          note.important ? kWarn : kInk));
                    noteY += 4.5;
                }
            }
            const double mid = top + 15;
            if (bus) {
                for (int i = 0; i < 3; ++i) {
                    const double stubY = mid - 4 + i * 4;
                    items.push_back(line(trunk[i], stubY, boxLeft, stubY, kInk, 0.4));
                    items.push_back(circle(trunk[i], stubY, 0.7));
                    items.push_back(label(boxLeft - 1.5, stubY - 0.6, trunkNames[i], 2.2, Item::Anchor::End));
                }
                lastStub = mid + 4;
            }
            // Power: logic supply and ground from the right.
            items.push_back(line(boxRight, mid - 2, 290, mid - 2, kSupply, 0.4));
            items.push_back(line(boxRight, mid + 2, 296, mid + 2, kGround, 0.4));
            items.push_back(circle(290, mid - 2, 0.7, kSupply));
            items.push_back(circle(296, mid + 2, 0.7));
            lastPower = mid + 2;
            items.push_back(label(boxRight + 2, mid - 3, "5 V in", 2.2));
            items.push_back(label(boxRight + 2, mid + 5.2, "GND", 2.2));
        };
        m_notes = model::busNotes(m_game);
        for (const Component* board : chain) {
            boardBox(*board, y, true);
            y += 38;
        }
        // The trunk from the master down to the last board.
        for (int i = 0; i < 3 && !chain.empty(); ++i) {
            const double from = masterY - 4 + i * 4;
            items.push_back(line(trunk[i], from, boxLeft, from, kInk, 0.4));
            items.push_back(line(trunk[i], from, trunk[i], std::max(lastStub - 8 + i * 4, from), kInk, 0.4));
        }
        if (!chain.empty()) {
            items.push_back(label(trunk[0] - 2, masterY - 6, "RS485", 3, Item::Anchor::End, true));
            items.push_back(label(trunk[0] - 2, masterY - 2, "one cable, board", 2.4, Item::Anchor::End));
            items.push_back(label(trunk[0] - 2, masterY + 1.5, "to board, in this order", 2.4, Item::Anchor::End));
        }

        std::vector<const Component*> others;
        for (const Value& yamlBoard : listOf(m_yaml, "boards")) {
            const auto found = m_boards.find(number(yamlBoard, "number"));
            if (found != m_boards.end() && !onBus.count(found->second) && !flag(yamlBoard, "virtual")) {
                others.push_back(found->second);
            }
        }
        if (!others.empty()) {
            y += 4;
            items.push_back(label(boxLeft, y, "Not placed on the bus yet: set Place on the RS485 bus on the board's form",
                                  3, Item::Anchor::Start, true, kWarn));
            y += 6;
            for (const Component* board : others) {
                boardBox(*board, y, false);
                y += 38;
            }
        }

        // The power supply at the top of the power rails.
        const double railBottom = lastPower;
        items.push_back(rect(275, 32, 330, 50, "#fbeeee"));
        items.push_back(label(278, 39, "Power supply", 4, Item::Anchor::Start, true));
        items.push_back(label(278, 45, "5 V logic for the boards", 2.8));
        items.push_back(line(290, 50, 290, std::max(railBottom, 50.0), kSupply, 0.5));
        items.push_back(line(296, 50, 296, std::max(railBottom, 50.0), kGround, 0.5));

        y += 2;
        for (const model::BusNote& note : m_notes) {
            if (!note.board) {
                items.push_back(label(kMargin, y, shortText(text::render(note.text), 160), 3,
                                      Item::Anchor::Start, note.important, note.important ? kWarn : kInk));
                y += 5;
            }
        }
        items.push_back(label(kMargin, y + 2,
                              "Switches share one common ground per board, from its GND. Every coil has two "
                              "wires of its own to its own pair of terminals: never bridge them (EMI).",
                              3, Item::Anchor::Start, true));
        for (const Value& board : listOf(m_yaml, "boards")) {
            if (flag(board, "virtual")) {
                y += 5;
                items.push_back(label(kMargin, y + 2,
                                      "Board " + std::to_string(number(board, "number")) + " (" +
                                          shortText(text(board, "description"), 50) +
                                          ") is virtual: the host's only, nothing to wire.",
                                      3, Item::Anchor::Start, false, kGrey));
            }
        }
        sheet.height = y + 12;
        return sheet;
    }

    static std::string addressText(const std::string& type, int64_t n)
    {
        const std::vector<model::AddressSwitch> address = model::addressSwitches(type, n);
        if (address.empty()) {
            return std::to_string(n) + ": cannot be set on this board";
        }
        std::string result = std::to_string(n) + ":";
        for (const model::AddressSwitch& position : address) {
            result += " " + std::to_string(position.label) + (position.on ? " ON" : " off");
        }
        return result;
    }

    // --- A board ---

    struct Pin {
        int connector = 0;
        int gpio = -1;
        std::string role;
    };

    // What is on a connector: one line of the board's sheet.
    struct Row {
        int connector = 0;
        std::string pinLabel;
        std::string role;
        // Empty for a free connector.
        std::string what;
        std::string id;
        // The wire from the connector, and the wire from the device on to a rail.
        std::string pinWire;
        int pinWireIndex = -1;
        std::string railWire;
        int railWireIndex = -1;
        // Ground: the switches' common ground. Supply: the device's own supply wire, to its own
        // +48V terminal beside its output where the board has one, else to its own feed.
        enum class Rail { None, Ground, Supply } rail = Rail::None;
        bool colorsKnownHere = true;
        // The terminal on the board, where the tool knows it (J11.4).
        std::string terminal;
        // A +48V terminal: the output connector it belongs to.
        int supplyOf = 0;
    };

    // The terminal blocks of an IO_16_8_1's high power outputs (Hardware_IO_16_8_1, OUT8 sheet):
    // each output has a +48V terminal of its own beside it, so that every coil is wired back and
    // forth with its own two wires. Connector 17 is Out_1. J11.1 and J11.2 feed the 48 V in.
    static const std::map<int, std::pair<std::string, std::string>>& io1681OutputTerminals()
    {
        static const std::map<int, std::pair<std::string, std::string>> terminals = {
            {17, {"J11.3", "J11.4"}}, {18, {"J11.5", "J11.6"}}, {19, {"J10.1", "J10.2"}},
            {20, {"J10.3", "J10.4"}}, {21, {"J10.5", "J10.6"}}, {22, {"J9.1", "J9.2"}},
            {23, {"J9.3", "J9.4"}},   {24, {"J9.5", "J9.6"}},
        };
        return terminals;
    }

    std::vector<Pin> pinsOf(const model::BoardType* type) const
    {
        std::vector<Pin> pins;
        if (type) {
            for (const model::BoardPin& pin : type->pins) {
                std::string role;
                switch (pin.role) {
                case model::PinRole::Input: role = "in"; break;
                case model::PinRole::Output: role = "out"; break;
                case model::PinRole::Lamp: role = "lamp"; break;
                case model::PinRole::Led: role = "LED"; break;
                }
                pins.push_back({pin.connector, pin.gpio, role});
            }
            std::sort(pins.begin(), pins.end(),
                      [](const Pin& a, const Pin& b) { return a.connector < b.connector; });
        }
        return pins;
    }

    // The matrices' lines on the board, by connector, as wiring.md gives them (Wiring.cpp).
    static std::map<int, std::pair<bool, int>> switchMatrixLines(const std::string& type, int rows)
    {
        // connector -> (column?, index)
        std::map<int, std::pair<bool, int>> lines;
        if (type == "IO_16x8_matrix") {
            for (int i = 0; i < 8; ++i) {
                lines[17 + i] = {true, i};
            }
            for (int i = 0; i < std::min(rows, 16); ++i) {
                lines[1 + i] = {false, i};
            }
        } else if (type == "IO_16_8_1" || type.empty()) {
            for (int i = 0; i < 4; ++i) {
                lines[13 + i] = {true, i};
            }
            for (int i = 0; i < rows && 13 - rows + i >= 1; ++i) {
                lines[13 - rows + i] = {false, i};
            }
        }
        return lines;
    }

    static std::map<int, std::pair<bool, int>> lampMatrixLines(const std::string& type, int rows)
    {
        std::map<int, std::pair<bool, int>> lines;
        if (type == "Out_8x10") {
            for (int i = 0; i < 8; ++i) {
                lines[11 + i] = {true, i};
            }
            for (int i = 0; i < std::min(rows, 10); ++i) {
                lines[1 + i] = {false, i};
            }
        }
        return lines;
    }

    const Value* matrixOn(const char* section, int64_t board) const
    {
        const Value* matrix = m_yaml.find(section);
        return matrix && matrix->isMap() && number(*matrix, "board", -1) == board ? matrix : nullptr;
    }

    // The color of a matrix line, from a switch on it: a matrix switch's first wire goes to its
    // row, the second to its column.
    std::string matrixLineColor(const Value& matrix, bool column, int index) const
    {
        const int rows = static_cast<int>(std::max<int64_t>(1, number(matrix, "rows", 1)));
        for (const Value& device : listOf(matrix, "switches")) {
            const int64_t position = number(device, "port");
            if ((column ? position / rows : position % rows) != index) {
                continue;
            }
            const auto found = m_matrixSwitches.find(position);
            if (found != m_matrixSwitches.end()) {
                const std::string& color = column ? found->second.wire1 : found->second.wire0;
                if (!color.empty()) {
                    return color;
                }
            }
        }
        return {};
    }

    DiagramSheet boardSheet(const Value& board, const std::string& subtitle)
    {
        const int64_t n = number(board, "number");
        const std::string typeName = text(board, "type");
        const model::BoardType* type = model::boardType(typeName);
        if (type && !typeName.empty() && type->name != typeName) {
            type = nullptr;
        }
        DiagramSheet sheet;
        sheet.title = "Board " + std::to_string(n);
        sheet.width = kSheetWidth;
        auto& items = sheet.items;
        const auto boardComponent = m_boards.find(n);
        Item title = label(kMargin, 14,
                           "Board " + std::to_string(n) + ": " + shortText(text(board, "description"), 60),
                           6, Item::Anchor::Start, true);
        if (boardComponent != m_boards.end()) {
            title.componentId = boardComponent->second->id;
        }
        items.push_back(title);
        std::string facts = (type ? type->name : std::string("unknown type")) + "   ADDRESS " +
                            addressText(typeName, n);
        if (boardComponent != m_boards.end()) {
            if (const std::optional<int> position = model::busPosition(*boardComponent->second)) {
                facts += "   place " + std::to_string(*position) + " on the RS485 bus";
            }
        }
        items.push_back(label(kMargin, 20, facts, 3.2));
        // What to set on the bus on this board: its jumpers.
        double noteY = 20;
        for (const model::BusNote& note : model::busNotes(m_game)) {
            if (boardComponent != m_boards.end() && note.board == boardComponent->second && noteY < 30) {
                items.push_back(label(200, noteY, shortText(text::render(note.text), 110), 2.8,
                                      Item::Anchor::Start, note.important, note.important ? kWarn : kInk));
                noteY += 4.5;
            }
        }
        items.push_back(label(kMargin, 25, subtitle, 2.8, Item::Anchor::Start, false, kGrey));

        // Every connector of the board, and what is wired to it.
        // Keyed by twice the connector, so that an output's +48V terminal comes right before it.
        std::map<int, Row> rows;
        const bool io1681 = type && type->name == "IO_16_8_1";
        for (const Pin& pin : pinsOf(type)) {
            Row row;
            row.connector = pin.connector;
            row.pinLabel = std::to_string(pin.connector);
            row.role = pin.role;
            if (io1681 && pin.role == "out") {
                const auto& [supply, output] = io1681OutputTerminals().at(pin.connector);
                row.terminal = output;
                Row plus;
                plus.connector = pin.connector;
                plus.pinLabel = "+48V";
                plus.role = "+48V " + supply;
                plus.supplyOf = pin.connector;
                rows[2 * pin.connector - 1] = plus;
                row.role = "out " + output;
            }
            rows[2 * pin.connector] = row;
        }
        auto connectorOf = [&](const Value& device) -> int {
            const std::optional<int64_t> gpio = device.find("port") ? device.find("port")->toInteger()
                                                                    : std::nullopt;
            if (type && gpio) {
                for (const model::BoardPin& pin : type->pins) {
                    if (pin.gpio == *gpio) {
                        return 2 * pin.connector;
                    }
                }
            }
            // Not on a connector of the board: listed after its connectors by GPIO.
            const int key = 2000 + 2 * static_cast<int>(gpio.value_or(0));
            rows[key].connector = key;
            rows[key].pinLabel = "GPIO " + std::to_string(gpio.value_or(0));
            return key;
        };
        auto deviceOf = [&](bool isSwitch, const Value& device) -> Device {
            const auto found = m_devices.find({isSwitch, n, number(device, "port", -1)});
            return found == m_devices.end() ? Device{} : found->second;
        };
        for (const Value& device : listOf(m_yaml, "switches")) {
            if (number(device, "board", -1) != n) {
                continue;
            }
            Row& row = rows[connectorOf(device)];
            const Device project = deviceOf(true, device);
            row.what = "Switch " + std::to_string(number(device, "number")) + "  " +
                       shortText(text(device, "description"), 34);
            row.id = project.id;
            row.pinWire = project.wire0;
            row.pinWireIndex = 0;
            row.railWire = project.wire1;
            row.railWireIndex = 1;
            row.rail = Row::Rail::Ground;
        }
        for (const Value& device : listOf(m_yaml, "pwmOutput")) {
            if (number(device, "board", -1) != n) {
                continue;
            }
            Row& row = rows[connectorOf(device)];
            const Device project = deviceOf(false, device);
            std::string kind = text(device, "type");
            if (!kind.empty()) {
                kind[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(kind[0])));
            }
            row.what = (kind.empty() ? std::string("Output") : kind) + " " +
                       std::to_string(number(device, "number")) +
                       (flag(device, "holdWinding") ? " (hold)" : "") + "  " +
                       shortText(text(device, "description"), 30);
            row.id = project.id;
            // An output's first wire is its supply side, the second its driver's.
            row.pinWire = project.wire1;
            row.pinWireIndex = 1;
            row.railWire = project.wire0;
            row.railWireIndex = 0;
            row.rail = Row::Rail::Supply;
        }
        for (const Value& string : listOf(m_yaml, "ledStripes")) {
            if (number(string, "board", -1) != n) {
                continue;
            }
            Row& row = rows[connectorOf(string)];
            row.what = "LED string  " + shortText(text(string, "description"), 24) + "  (" +
                       std::to_string(number(string, "amount")) + " × " + text(string, "ledType") + ")";
            const auto found = m_ledStrings.find(text(string, "description"));
            row.id = found == m_ledStrings.end() ? std::string() : found->second;
            row.colorsKnownHere = false;
        }
        const Value* switchMatrix = matrixOn("switchMatrix", n);
        const Value* lampMatrix = matrixOn("lampMatrix", n);
        auto matrixRows = [](const Value& matrix) {
            return static_cast<int>(std::max<int64_t>(1, number(matrix, "rows", 1)));
        };
        if (switchMatrix) {
            for (const auto& [connector, which] :
                 switchMatrixLines(type ? type->name : typeName, matrixRows(*switchMatrix))) {
                Row& row = rows[2 * connector];
                row.what = std::string("Switch matrix ") + (which.first ? "column " : "row ") +
                           std::to_string(which.second + 1) + (which.first ? " (strobe)" : " (return)");
                row.id = m_switchMatrixId;
                row.pinWire = matrixLineColor(*switchMatrix, which.first, which.second);
                row.colorsKnownHere = false;
            }
        }
        if (lampMatrix) {
            for (const auto& [connector, which] :
                 lampMatrixLines(type ? type->name : typeName, matrixRows(*lampMatrix))) {
                Row& row = rows[2 * connector];
                row.what = std::string("Lamp matrix ") + (which.first ? "column " : "row ") +
                           std::to_string(which.second + 1) + (which.first ? " (high side)" : " (low side)");
                row.id = m_lampMatrixId;
                row.colorsKnownHere = false;
            }
        }

        // The board on the left, its connectors on its right edge; the devices in a column; the
        // switches' common ground as a rail on the right. An output has no rail: its two wires
        // go to its own two terminals.
        const double top = 36;
        const double boardLeft = kMargin + 4;
        const double boardRight = 62;
        const double deviceLeft = 135;
        const double deviceRight = 225;
        const double groundX = 290;
        const double feedX = 255;
        const double count = static_cast<double>(rows.size()) + 1 + (io1681 ? 2 : 0);
        const double bottom = top + (count - 1) * kRow + 4;
        items.push_back(rect(boardLeft, top - 4, boardRight, bottom, "#e8f1e4", kInk, 0.5));
        items.push_back(label((boardLeft + boardRight) / 2, top - 6, type ? type->name : "board", 3,
                              Item::Anchor::Middle, true));
        items.push_back(label(deviceLeft, top - 6, "Wired to it", 3, Item::Anchor::Start, true));
        bool anySwitch = false;
        bool anyOutput = false;
        double lastSwitch = 0;
        // The board's own ground terminal first, so that the switches' common ground runs from it
        // down to the last switch and crosses no output's wire.
        const double groundY = top;
        items.push_back(label(boardRight - 6, groundY + 1, "GND", 2.8, Item::Anchor::End, true));
        items.push_back(circle(boardRight - 2.5, groundY, 1));
        double y = top + kRow;
        for (const auto& [key, row] : rows) {
            if (row.supplyOf) {
                // An output's own +48V terminal: wired when its output is, with the output's
                // supply wire (drawn with the output, below).
                const auto output = rows.find(key + 1);
                const bool used = output != rows.end() && !output->second.what.empty();
                items.push_back(label(boardRight - 6, y + 1, row.pinLabel, 2.4, Item::Anchor::End, used,
                                      used ? kSupply : kGrey));
                items.push_back(label(boardLeft + 2, y + 1, row.role, 2.2, Item::Anchor::Start, false, kGrey));
                items.push_back(circle(boardRight - 2.5, y, 1, used ? kSupply : "#ffffff"));
                y += kRow;
                continue;
            }
            const bool used = !row.what.empty();
            items.push_back(label(boardRight - 6, y + 1, row.pinLabel, 2.8, Item::Anchor::End, used));
            items.push_back(label(boardLeft + 2, y + 1, row.role, 2.2, Item::Anchor::Start, false, kGrey));
            items.push_back(circle(boardRight - 2.5, y, 1, used ? kInk : "#ffffff"));
            if (used) {
                // The pin shows what it drives, for the live view.
                items.back().componentId = row.id;
            }
            if (!used) {
                items.push_back(label(boardRight + 4, y + 1, "free", 2.4, Item::Anchor::Start, false, kGrey));
                y += kRow;
                continue;
            }
            wire(sheet, boardRight - 1.5, deviceLeft, y, row.pinWire,
                 row.colorsKnownHere ? row.id : std::string(), row.colorsKnownHere ? row.pinWireIndex : -1);
            if (!row.colorsKnownHere && !row.pinWire.empty()) {
                // A matrix line's color, from its switches: shown, but entered on the switches.
                items.back().componentId.clear();
            } else if (!row.colorsKnownHere) {
                // An LED string's data line: no color to enter, but the live view lights it.
                items.back().componentId = row.id;
            }
            // An output beside its own +48V terminal: the device spans both rows, the supply wire
            // from the terminal above, the driver's from the output.
            const auto above = rows.find(key - 1);
            const bool paired = row.rail == Row::Rail::Supply && above != rows.end() &&
                                above->second.supplyOf == row.connector;
            if (paired) {
                wire(sheet, boardRight - 1.5, deviceLeft, y - kRow, row.railWire, row.id, row.railWireIndex);
            }
            Item box = rect(deviceLeft, y - 2.8 - (paired ? kRow : 0), deviceRight, y + 2.8, "#ffffff");
            box.componentId = row.id;
            items.push_back(box);
            Item what = label(deviceLeft + 1.5, y + 1 - (paired ? kRow / 2 : 0), row.what, 2.7);
            what.componentId = row.id;
            items.push_back(what);
            if (row.rail == Row::Rail::Ground) {
                wire(sheet, deviceRight, groundX, y, row.railWire, row.id, row.railWireIndex);
                items.push_back(circle(groundX, y, 0.8));
                lastSwitch = y;
                anySwitch = true;
            } else if (row.rail == Row::Rail::Supply && !paired) {
                // No supply terminal of its own on the board (an input used as an output): the
                // device's supply wire goes to its own feed, bridged with no other device.
                wire(sheet, deviceRight, feedX, y, row.railWire, row.id, row.railWireIndex);
                items.push_back(circle(feedX, y, 0.8, kSupply));
                items.push_back(label(feedX + 2, y + 1, "+ its own supply wire", 2.4, Item::Anchor::Start,
                                      false, kSupply));
            }
            anyOutput = anyOutput || row.rail == Row::Rail::Supply;
            y += kRow;
        }
        if (anySwitch) {
            items.push_back(line(groundX, groundY, groundX, lastSwitch, kGround, 0.8));
            items.push_back(line(boardRight - 1.5, groundY, groundX, groundY, kGround, 0.8));
            items.push_back(label(groundX + 2, groundY - 1, "Common ground", 3, Item::Anchor::Start, true));
            items.push_back(label(groundX + 2, groundY + 2.4, "of the switches", 2.4));
        } else {
            items.push_back(line(boardRight - 1.5, groundY, boardRight + 20, groundY, kGround, 0.8));
            items.push_back(label(boardRight + 22, groundY + 1, "to the machine's ground", 2.4));
        }
        if (io1681) {
            // The coils' power comes into the board, not to the coils: 48 V nominal, up to 60 V.
            items.push_back(label(boardRight - 6, y + 1, "48V in", 2.8, Item::Anchor::End, true, kSupply));
            items.push_back(label(boardLeft + 2, y + 1, "J11.1", 2.2, Item::Anchor::Start, false, kGrey));
            items.push_back(circle(boardRight - 2.5, y, 1, kSupply));
            items.push_back(line(boardRight - 1.5, y, deviceLeft, y, kSupply, 0.8));
            items.push_back(label(boardRight - 6, y + kRow + 1, "GND pwr", 2.8, Item::Anchor::End, true));
            items.push_back(label(boardLeft + 2, y + kRow + 1, "J11.2", 2.2, Item::Anchor::Start, false, kGrey));
            items.push_back(circle(boardRight - 2.5, y + kRow, 1));
            items.push_back(line(boardRight - 1.5, y + kRow, deviceLeft, y + kRow, kGround, 0.8));
            items.push_back(rect(deviceLeft, y - 2.8, deviceRight, y + kRow + 2.8, "#fbeeee"));
            items.push_back(label(deviceLeft + 1.5, y + 1, "Coil power supply, 48 V (up to 60 V)", 2.7,
                                  Item::Anchor::Start, true));
            items.push_back(label(deviceLeft + 1.5, y + kRow + 1, "feeds the board's +48V terminals", 2.4));
            y += 2 * kRow;
        }
        y += 5;
        if (anyOutput) {
            items.push_back(label(kMargin, y,
                                  "Every coil, flasher and motor has two wires of its own, both back to its "
                                  "own terminals on the board (+48V and its output).",
                                  2.8, Item::Anchor::Start, true, kWarn));
            items.push_back(label(kMargin, y + 4.5,
                                  "Never bridge their supplies or returns between devices: the pairs keep the "
                                  "current loops small, against interference (EMI).",
                                  2.8, Item::Anchor::Start, true, kWarn));
            y += 11;
        }

        items.push_back(label(kMargin, y,
                              "Wire colors as the manual writes them, base color first. A blank "
                              "(________) is a color not entered yet: enter it on the device.",
                              2.6, Item::Anchor::Start, false, kGrey));
        y += 8;
        if (switchMatrix) {
            y = matrixGrid(sheet, *switchMatrix, "switches", "Switch matrix", y);
        }
        if (lampMatrix) {
            y = matrixGrid(sheet, *lampMatrix, "lamps", "Lamp matrix", y);
        }
        for (const Value& string : listOf(m_yaml, "ledStripes")) {
            if (number(string, "board", -1) == n) {
                y = ledChain(sheet, string, y);
            }
        }
        sheet.height = y + 6;
        return sheet;
    }

    // A matrix as a grid: a column per column line, a row per row line, the device in its cell.
    double matrixGrid(DiagramSheet& sheet, const Value& matrix, const char* list,
                      const std::string& heading, double y)
    {
        const int rows = static_cast<int>(std::max<int64_t>(1, number(matrix, "rows", 1)));
        int columns = 0;
        for (const Value& device : listOf(matrix, list)) {
            columns = std::max<int>(columns, static_cast<int>(number(device, "port") / rows) + 1);
        }
        sheet.items.push_back(label(kMargin, y, heading + ": " + shortText(text(matrix, "description"), 50),
                                    3.6, Item::Anchor::Start, true));
        y += 4;
        if (columns == 0) {
            return y + 4;
        }
        const double cellW = std::min(45.0, (kSheetWidth - 2 * kMargin - 18) / columns);
        const double cellH = 6;
        const double left = kMargin + 18;
        for (int c = 0; c < columns; ++c) {
            sheet.items.push_back(label(left + c * cellW + cellW / 2, y + 3.5, "column " + std::to_string(c + 1),
                                        2.6, Item::Anchor::Middle, true));
        }
        y += 5;
        for (int r = 0; r < rows; ++r) {
            sheet.items.push_back(label(kMargin, y + r * cellH + 4, "row " + std::to_string(r + 1), 2.6,
                                        Item::Anchor::Start, true));
            for (int c = 0; c < columns; ++c) {
                sheet.items.push_back(rect(left + c * cellW, y + r * cellH, left + (c + 1) * cellW,
                                           y + (r + 1) * cellH, "#ffffff", kGrey, 0.2));
            }
        }
        const std::size_t chars = static_cast<std::size_t>(std::max(6.0, cellW / 1.45));
        for (const Value& device : listOf(matrix, list)) {
            const int64_t position = number(device, "port");
            const int c = static_cast<int>(position / rows);
            const int r = static_cast<int>(position % rows);
            Item cell = label(left + c * cellW + 1, y + r * cellH + 4,
                              shortText(std::to_string(number(device, "number")) + " " +
                                            text(device, "description"),
                                        chars),
                              2.3);
            if (std::string(list) == "switches") {
                const auto found = m_matrixSwitches.find(position);
                if (found != m_matrixSwitches.end()) {
                    cell.componentId = found->second.id;
                }
            }
            sheet.items.push_back(cell);
        }
        return y + rows * cellH + 8;
    }

    // The PPUC/CPU's LED ports with the strings on them.
    DiagramSheet cpuSheet(const std::string& subtitle)
    {
        DiagramSheet sheet;
        sheet.title = std::string(model::kCpuTypeName);
        sheet.width = kSheetWidth;
        auto& items = sheet.items;
        items.push_back(label(kMargin, 14, "PPUC/CPU: LED ports", 6, Item::Anchor::Start, true));
        items.push_back(label(kMargin, 20, "the RS485 bus master, no ADDRESS", 3.2));
        items.push_back(label(kMargin, 25, subtitle, 2.8, Item::Anchor::Start, false, kGrey));
        const model::BoardType* type = model::boardType(model::kCpuTypeName);
        const double top = 36;
        const double boardLeft = kMargin + 4;
        const double boardRight = 62;
        const double deviceLeft = 135;
        const double deviceRight = 225;
        double y = top;
        items.push_back(rect(boardLeft, top - 4, boardRight,
                             top + static_cast<double>(type->pins.size() - 1) * kRow + 4, "#e8f1e4",
                             kInk, 0.5));
        items.push_back(label((boardLeft + boardRight) / 2, top - 6, type->name, 3,
                              Item::Anchor::Middle, true));
        items.push_back(label(deviceLeft, top - 6, "Wired to it", 3, Item::Anchor::Start, true));
        for (const model::BoardPin& pin : type->pins) {
            const Value* string = nullptr;
            for (const Value& candidate : listOf(m_yaml, "cpuLedStripes")) {
                if (number(candidate, "port", -1) == pin.gpio) {
                    string = &candidate;
                    break;
                }
            }
            items.push_back(label(boardRight - 6, y + 1, std::to_string(pin.connector), 2.8,
                                  Item::Anchor::End, string != nullptr));
            items.push_back(label(boardLeft + 2, y + 1, "LED", 2.2, Item::Anchor::Start, false, kGrey));
            items.push_back(circle(boardRight - 2.5, y, 1, string ? kInk : "#ffffff"));
            if (string) {
                const auto found = m_ledStrings.find(text(*string, "description"));
                const std::string id = found == m_ledStrings.end() ? std::string() : found->second;
                wire(sheet, boardRight - 1.5, deviceLeft, y, {});
                Item box = rect(deviceLeft, y - 2.8, deviceRight, y + 2.8);
                box.componentId = id;
                items.push_back(box);
                Item what = label(deviceLeft + 1.5, y + 1,
                                  "LED string  " + shortText(text(*string, "description"), 24) + "  (" +
                                      std::to_string(number(*string, "amount")) + " × " +
                                      text(*string, "ledType") + ")",
                                  2.7);
                what.componentId = id;
                items.push_back(what);
            } else {
                items.push_back(label(boardRight + 4, y + 1, "free", 2.4, Item::Anchor::Start, false,
                                      kGrey));
            }
            y += kRow;
        }
        y += 5;
        items.push_back(label(kMargin, y,
                              "Plays effects only, no single lamps. A long string needs a power supply of "
                              "its own, with its ground connected to the PPUC/CPU's.",
                              2.8, Item::Anchor::Start, true));
        y += 8;
        for (const Value& string : listOf(m_yaml, "cpuLedStripes")) {
            y = ledChain(sheet, string, y);
        }
        sheet.height = y + 6;
        return sheet;
    }

    // An LED string in the order it is wired: data in at the first LED, on to the last.
    double ledChain(DiagramSheet& sheet, const Value& string, double y)
    {
        sheet.items.push_back(label(kMargin, y,
                                    "LED string: " + shortText(text(string, "description"), 50) +
                                        " (data in at 1)",
                                    3.6, Item::Anchor::Start, true));
        y += 4;
        const auto stringId = m_ledStrings.find(text(string, "description"));
        std::map<int64_t, std::string> leds;
        for (const auto& [key, role] : {std::pair{"lamps", "lamp"}, std::pair{"flashers", "flasher"},
                                        std::pair{"gi", "GI"}}) {
            for (const Value& led : listOf(string, key)) {
                std::string& entry = leds[number(led, "ledNumber")];
                entry += (entry.empty() ? "" : " / ") + model::lampText(led) + " " +
                         text(led, "description");
                (void)role;
            }
        }
        // On the PPUC/CPU a place has no LED of its own: the segment it is in, or the whole string.
        if (!string.find("board")) {
            const std::vector<Value>& segments = listOf(string, "segments");
            for (int64_t position = 0; segments.empty() && position < number(string, "amount"); ++position) {
                leds[position] = "whole string";
            }
            for (const Value& segment : segments) {
                const int64_t last = std::min(number(segment, "to"), number(string, "amount") - 1);
                for (int64_t position = std::max<int64_t>(number(segment, "from"), 0); position <= last;
                     ++position) {
                    leds.emplace(position, "segment " + std::to_string(number(segment, "number")));
                }
            }
        }
        const int64_t amount = std::max<int64_t>(number(string, "amount"), 0);
        const int perRow = 8;
        const double boxW = (kSheetWidth - 2 * kMargin - (perRow - 1) * 4) / perRow;
        const double boxH = 9;
        for (int64_t position = 0; position < amount; ++position) {
            const int column = static_cast<int>(position % perRow);
            const double x = kMargin + column * (boxW + 4);
            const double top = y + static_cast<double>(position / perRow) * (boxH + 4);
            const auto found = leds.find(position);
            // The LED on this place, so the box opens it and the live view lights it.
            std::string ledId;
            if (stringId != m_ledStrings.end()) {
                const auto led = m_leds.find({stringId->second, position});
                ledId = led == m_leds.end() ? std::string() : led->second;
            }
            sheet.items.push_back(rect(x, top, x + boxW, top + boxH,
                                       found == leds.end() ? "#f4f4f4" : "#fffbe6", kInk, 0.25));
            sheet.items.back().componentId = ledId;
            sheet.items.push_back(label(x + 1.2, top + 3.4, std::to_string(position + 1), 2.6,
                                        Item::Anchor::Start, true));
            sheet.items.back().componentId = ledId;
            sheet.items.push_back(label(x + 1.2, top + 7.2,
                                        found == leds.end() ? std::string("not used")
                                                            : shortText(found->second, 30),
                                        2.2, Item::Anchor::Start, false,
                                        found == leds.end() ? kGrey : kInk));
            sheet.items.back().componentId = ledId;
            if (column + 1 < perRow && position + 1 < amount) {
                sheet.items.push_back(line(x + boxW, top + boxH / 2, x + boxW + 4, top + boxH / 2, kInk, 0.4));
            }
        }
        const int64_t lines = (amount + perRow - 1) / perRow;
        return y + static_cast<double>(lines) * (boxH + 4) + 6;
    }

    const model::Game& m_game;
    Value m_yaml;
    std::map<int64_t, const Component*> m_boards;
    // (switch?, board number, GPIO) -> the device.
    std::map<std::tuple<bool, int64_t, int64_t>, Device> m_devices;
    std::map<int64_t, Device> m_matrixSwitches;
    std::map<std::string, std::string> m_ledStrings;
    // (LED string ID, place in it) -> the LED.
    std::map<std::pair<std::string, int64_t>, std::string> m_leds;
    std::string m_switchMatrixId;
    std::string m_lampMatrixId;
    std::vector<model::BusNote> m_notes;
};

} // namespace

WireColor wireColor(const std::string& name)
{
    WireColor color;
    color.name = trim(name);
    std::vector<std::string> parts;
    std::string part;
    for (const char c : color.name) {
        if (c == '-' || c == '/' || c == ' ' || c == ',') {
            if (!part.empty()) {
                parts.push_back(part);
            }
            part.clear();
        } else {
            part += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    if (!part.empty()) {
        parts.push_back(part);
    }
    if (parts.empty() || parts.size() > 2) {
        return color;
    }
    const auto base = colorNames().find(parts[0]);
    if (base == colorNames().end()) {
        return color;
    }
    color.base = base->second;
    if (parts.size() == 2) {
        const auto tracer = colorNames().find(parts[1]);
        if (tracer == colorNames().end()) {
            color.base.clear();
            return color;
        }
        color.tracer = tracer->second;
    }
    color.known = true;
    return color;
}

std::vector<DiagramSheet> wiringDiagram(const model::Game& game, const std::string& variantId)
{
    if (!variants(game).empty()) {
        const Component* variant = variantId.empty() ? defaultVariant(game) : game.find(variantId);
        if (!variant || variant->kind != ComponentKind::Variant) {
            variant = defaultVariant(game);
        }
        const model::Game resolved = resolveVariant(game, variant->id);
        return Sheets(resolved, ioBoardsDocument(resolved))
            .draw("Variant: " + model::textField(variant->fields, "title") + "   ");
    }
    return Sheets(game, ioBoardsDocument(game)).draw({});
}

std::string wiringDiagramSvg(const std::vector<DiagramSheet>& sheets)
{
    const double gap = 10;
    double height = 0;
    double width = 0;
    for (const DiagramSheet& sheet : sheets) {
        height += sheet.height + (height > 0 ? gap : 0);
        width = std::max(width, sheet.width);
    }
    std::string out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    out += "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + mm(width) + "mm\" height=\"" + mm(height) +
           "mm\" viewBox=\"0 0 " + mm(width) + " " + mm(height) +
           "\" font-family=\"Helvetica, Arial, sans-serif\">\n";
    double offset = 0;
    for (const DiagramSheet& sheet : sheets) {
        out += "<g transform=\"translate(0 " + mm(offset) + ")\">\n";
        out += "<title>" + xml(sheet.title) + "</title>\n";
        out += "<rect x=\"0\" y=\"0\" width=\"" + mm(sheet.width) + "\" height=\"" + mm(sheet.height) +
               "\" fill=\"#ffffff\" stroke=\"#cccccc\" stroke-width=\"0.3\"/>\n";
        for (const DiagramItem& item : sheet.items) {
            const std::string dash = item.dashed ? " stroke-dasharray=\"1.5 1\"" : "";
            switch (item.kind) {
            case DiagramItem::Kind::Line:
                out += "<line x1=\"" + mm(item.x1) + "\" y1=\"" + mm(item.y1) + "\" x2=\"" + mm(item.x2) +
                       "\" y2=\"" + mm(item.y2) + "\" stroke=\"" + item.stroke + "\" stroke-width=\"" +
                       mm(item.width) + "\"" + dash + "/>\n";
                break;
            case DiagramItem::Kind::Wire: {
                const std::string ends = "x1=\"" + mm(item.x1) + "\" y1=\"" + mm(item.y1) + "\" x2=\"" +
                                         mm(item.x2) + "\" y2=\"" + mm(item.y2) + "\"";
                if (!item.color.known) {
                    out += "<line " + ends + " stroke=\"#8c8c8c\" stroke-width=\"0.5\" stroke-dasharray=\"1.5 1\"/>\n";
                    break;
                }
                // An outline, so that a white wire shows; the base color; the tracer as a stripe.
                out += "<line " + ends + " stroke=\"#1a1a1a\" stroke-width=\"" + mm(item.width + 0.3) + "\"/>\n";
                out += "<line " + ends + " stroke=\"" + item.color.base + "\" stroke-width=\"" + mm(item.width) +
                       "\"/>\n";
                if (!item.color.tracer.empty()) {
                    out += "<line " + ends + " stroke=\"" + item.color.tracer + "\" stroke-width=\"" +
                           mm(item.width * 0.45) + "\" stroke-dasharray=\"2.5 1.5\"/>\n";
                }
                break;
            }
            case DiagramItem::Kind::Rect:
                out += "<rect x=\"" + mm(std::min(item.x1, item.x2)) + "\" y=\"" + mm(std::min(item.y1, item.y2)) +
                       "\" width=\"" + mm(std::abs(item.x2 - item.x1)) + "\" height=\"" +
                       mm(std::abs(item.y2 - item.y1)) + "\" fill=\"" +
                       (item.fill.empty() ? std::string("none") : item.fill) + "\" stroke=\"" + item.stroke +
                       "\" stroke-width=\"" + mm(item.width) + "\"/>\n";
                break;
            case DiagramItem::Kind::Circle:
                out += "<circle cx=\"" + mm(item.x1) + "\" cy=\"" + mm(item.y1) + "\" r=\"" + mm(item.x2) +
                       "\" fill=\"" + (item.fill.empty() ? std::string("none") : item.fill) + "\" stroke=\"" +
                       item.stroke + "\" stroke-width=\"" + mm(item.width) + "\"/>\n";
                break;
            case DiagramItem::Kind::Text: {
                const char* anchor = item.anchor == DiagramItem::Anchor::Middle ? "middle"
                                     : item.anchor == DiagramItem::Anchor::End  ? "end"
                                                                                 : "start";
                out += "<text x=\"" + mm(item.x1) + "\" y=\"" + mm(item.y1) + "\" font-size=\"" + mm(item.size) +
                       "\" text-anchor=\"" + anchor + "\" fill=\"" + item.stroke + "\"" +
                       (item.bold ? " font-weight=\"bold\"" : "") + ">" + xml(item.text) + "</text>\n";
                break;
            }
            }
        }
        out += "</g>\n";
        offset += sheet.height + gap;
    }
    out += "</svg>\n";
    return out;
}

} // namespace ppucconfig::runtime
