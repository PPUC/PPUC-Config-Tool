#include "bus/BoardComparison.h"

#include <algorithm>
#include <set>

#include "model/Lamps.h"

namespace ppucconfig::bus {

using model::Component;
using model::ComponentKind;
using validate::Issue;
using validate::Severity;

namespace {

bool isVirtual(const Component& board)
{
    const value::Value* v = board.fields.find("virtual");
    return v && v->toBool().value_or(false);
}

Issue issue(Severity severity, std::string componentId, text::Message message)
{
    Issue i;
    i.severity = severity;
    i.componentId = std::move(componentId);
    i.message = text::render(message);
    i.text = std::move(message);
    return i;
}

// What the project's rules ask of the boards' firmware.
struct Need {
    uint32_t firmware;
    const char* what;
};

std::vector<Need> needs(const model::Game& game)
{
    std::vector<Need> out;
    bool gi = false;
    bool lampColor = false;
    bool fastFlip = false;
    for (const Component* rule : game.ofKind(ComponentKind::Rule)) {
        if (!model::isEnabled(rule->fields)) {
            continue;
        }
        const auto lua = rule->attachments.find("lua");
        if (lua == rule->attachments.end()) {
            continue;
        }
        gi = gi || lua->second.find("setGiProgram") != std::string::npos;
        lampColor = lampColor || lua->second.find("setLampColor") != std::string::npos;
        fastFlip = fastFlip || lua->second.find("fastFlip(") != std::string::npos;
    }
    if (gi) {
        out.push_back({kGiProgramFirmware, QT_TRANSLATE_NOOP("ppucconfig::core", "GI colours")});
    }
    if (fastFlip) {
        out.push_back({kFastFlipSwitchFirmware,
                       QT_TRANSLATE_NOOP("ppucconfig::core", "switching a fast flip")});
    }
    if (lampColor) {
        out.push_back({kLampColorFirmware, QT_TRANSLATE_NOOP("ppucconfig::core", "lamp colours")});
    }
    return out;
}

// Whether a string on the board has an LED that mixes three lamps, which older firmware leaves
// dark.
bool mixesLampsOnBoard(const model::Game& game, const std::string& boardId)
{
    for (const Component* string : game.childrenOf(boardId, ComponentKind::LedString)) {
        for (const Component* led : game.childrenOf(string->id, ComponentKind::Led)) {
            if (game.isActive(*led) && model::mixesLamps(led->fields) &&
                !model::mixesColors(led->fields)) {
                return true;
            }
        }
    }
    return false;
}

// Whether any insert takes its color from its lamps' levels. libppuc sends such colors only when
// every board knows them.
bool mixesColors(const model::Game& game)
{
    const std::vector<const Component*> leds = game.ofKind(ComponentKind::Led);
    return std::any_of(leds.begin(), leds.end(), [&game](const Component* led) {
        return game.isActive(*led) && model::mixesColors(led->fields);
    });
}

std::string versionText(uint32_t ordinal)
{
    return std::to_string((ordinal >> 16) & 0xff) + "." + std::to_string((ordinal >> 8) & 0xff) +
           "." + std::to_string(ordinal & 0xff);
}

} // namespace

std::string configuredBoardType(const Component& board)
{
    const std::string type = model::textField(board.fields, "type");
    return type.empty() ? "IO_16_8_1" : type;
}

Comparison compareBoards(const model::Game& game, const std::vector<BoardReport>& scan,
                         const std::map<std::string, std::string>& shipped)
{
    Comparison result;
    std::map<int, const BoardReport*> answering;
    for (const BoardReport& report : scan) {
        if (report.responded && report.board >= 0) {
            answering[report.board] = &report;
        }
    }
    std::map<int, const Component*> configured;
    for (const Component* board : game.ofKind(ComponentKind::Board)) {
        if (model::isEnabled(board->fields)) {
            configured[static_cast<int>(model::intField(board->fields, "number", -1))] = board;
        }
    }
    std::set<int> addresses;
    for (const auto& [address, board] : configured) {
        addresses.insert(address);
    }
    for (const auto& [address, report] : answering) {
        addresses.insert(address);
    }
    const std::vector<Need> wanted = needs(game);
    const bool mixed = mixesColors(game);

    for (const int address : addresses) {
        BoardRow row;
        row.address = address;
        const auto c = configured.find(address);
        const auto a = answering.find(address);
        if (a != answering.end()) {
            row.found = *a->second;
        }
        const std::string boardId = c != configured.end() ? c->second->id : std::string();
        const std::string where = std::to_string(address);
        if (c == configured.end()) {
            row.state = BoardState::NotConfigured;
            result.issues.push_back(issue(Severity::Warning, game.game().id,
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Board %1 (%2) answers on the bus, but the project has no "
                                  "board with this address."),
                    where, row.found.type)));
        } else {
            row.componentId = boardId;
            row.configuredType = configuredBoardType(*c->second);
            if (isVirtual(*c->second)) {
                row.state = a == answering.end() ? BoardState::Virtual : BoardState::VirtualAnswers;
                if (row.state == BoardState::VirtualAnswers) {
                    result.issues.push_back(issue(Severity::Error, boardId,
                        text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                          "Board %1 is virtual, played by the host, but a "
                                          "board answers at its address."),
                            where)));
                }
            } else if (a == answering.end()) {
                row.state = BoardState::Missing;
                result.issues.push_back(issue(Severity::Error, boardId,
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "Board %1 does not answer on the bus."),
                        where)));
            } else if (!row.found.type.empty() && row.found.type != row.configuredType) {
                row.state = BoardState::TypeDiffers;
                result.issues.push_back(issue(Severity::Error, boardId,
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "Board %1 is configured as %2 but is a %3: its pins mean "
                                      "something else. Fix the type or the board's address."),
                        where, row.configuredType, row.found.type)));
            } else {
                row.state = BoardState::Present;
            }
        }

        if (a != answering.end() && row.state != BoardState::VirtualAnswers) {
            const uint32_t running = firmwareOrdinal(row.found.firmware);
            const std::string id = boardId.empty() ? game.game().id : boardId;
            if (const auto s = shipped.find(row.found.type); s != shipped.end() &&
                running != 0 && firmwareOrdinal(s->second) > running) {
                result.issues.push_back(issue(Severity::Warning, id,
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "Board %1 runs firmware %2; ppuc comes with %3. Update it "
                                      "in Run, Boards."),
                        where, row.found.firmware, s->second)));
            }
            if (!boardId.empty() && running != 0 && running < kMixedLampsFirmware &&
                mixesLampsOnBoard(game, boardId)) {
                result.issues.push_back(issue(Severity::Error, boardId,
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "Board %1 runs firmware %2; its LEDs that mix three lamps "
                                      "stay dark before %3."),
                        where, row.found.firmware, versionText(kMixedLampsFirmware))));
            }
            if (!boardId.empty() && running != 0 && running < kLampColorFirmware && mixed) {
                result.issues.push_back(issue(Severity::Error, boardId,
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "Board %1 runs firmware %2; every board needs %3 for LEDs "
                                      "that mix colors, or they stay white."),
                        where, row.found.firmware, versionText(kLampColorFirmware))));
            }
            if (!boardId.empty()) {
                for (const Need& need : wanted) {
                    if (running != 0 && running < need.firmware) {
                        result.issues.push_back(issue(Severity::Error, boardId,
                            text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                              "Board %1 runs firmware %2, but the rules use %3, "
                                              "which needs %4."),
                                where, row.found.firmware, text::message(need.what),
                                versionText(need.firmware))));
                    }
                }
            }
        }
        result.rows.push_back(std::move(row));
    }
    return result;
}

} // namespace ppucconfig::bus
