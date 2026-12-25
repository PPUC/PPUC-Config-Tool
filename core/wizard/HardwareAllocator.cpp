#include "wizard/HardwareAllocator.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <set>

#include "model/BoardTypes.h"
#include "wizard/Platform.h"

namespace ppucconfig::wizard {

namespace {

constexpr const char* kIoBoard = "IO_16_8_1";
constexpr const char* kOptoBoard = "Opto_16";

// How much longer a playfield is than it is wide: a step in y covers about twice the distance a
// step in x does, and "nearest" has to know.
constexpr double kAspect = 2.0;

// Squared, since only comparisons are made and the root changes no order.
double distance(Point a, Point b)
{
    const double dx = a.x - b.x;
    const double dy = (a.y - b.y) * kAspect;
    return dx * dx + dy * dy;
}

std::optional<Point> centre(const std::vector<Point>& points)
{
    if (points.empty()) {
        return std::nullopt;
    }
    Point sum;
    for (const Point& point : points) {
        sum.x += point.x;
        sum.y += point.y;
    }
    return Point{sum.x / static_cast<double>(points.size()),
                 sum.y / static_cast<double>(points.size())};
}

// The connector pins of a board type for one role, in connector order. The board types are the
// tool's (model/BoardTypes.h): their ranges are the ones config-tool's BoardCapacity states, and
// the GPIOs behind them the ones of config-tool's boards/*.php.
std::vector<int> connectorPins(const std::string& type, model::PinRole role)
{
    std::vector<int> pins;
    if (const model::BoardType* boardType = model::boardType(type)) {
        for (const model::BoardPin& pin : boardType->pins) {
            if (pin.role == role) {
                pins.push_back(pin.connector);
            }
        }
    }
    return pins;
}

Group groupOf(const std::string& location)
{
    // Backbox devices ride on the cabinet's boards rather than ones of their own.
    return location == kLocationPlayfield ? Group::Playfield : Group::Cabinet;
}

struct Board {
    int index = 0;
    Group group = Group::Playfield;
    std::string type;
    std::vector<int> freeInputs;
    std::vector<int> freeOutputs;
    bool ledUsed = false;
    // Where the devices placed on it are, for finding the board nearest a device. Empty when the
    // manual had no location pages, which is the usual case.
    std::vector<Point> positions;
    std::string description;
};

struct CoGroup {
    std::vector<int> switches;
    std::vector<int> coils;
};

class Allocator {
public:
    explicit Allocator(const DeviceData& devices)
        : m_devices(devices)
    {
    }

    Plan run()
    {
        expandSwitches();
        expandCoils();
        const std::vector<CoGroup> groups = coLocatedGroups();
        std::set<int> groupedSwitches;
        std::set<int> groupedCoils;
        for (const CoGroup& group : groups) {
            groupedSwitches.insert(group.switches.begin(), group.switches.end());
            groupedCoils.insert(group.coils.begin(), group.coils.end());
        }

        // 1. The cabinet first: its boards, and so its spare outputs, have to be known before
        // deciding how many playfield boards to add. A device that has to share a board with
        // another waits for its group (step 3); config-tool placed it here and again there,
        // which spent a pin it never used.
        for (const PlannedCoil& coil : m_allCoils) {
            if (groupOf(coil.entry.location) != Group::Cabinet ||
                groupedCoils.count(coil.entry.number)) {
                continue;
            }
            placeCoil(boardWithRoom(Group::Cabinet, kIoBoard, 0, 1), coil);
        }
        for (const PlannedSwitch& entry : m_allSwitches) {
            if (entry.entry.opto || groupOf(entry.entry.location) != Group::Cabinet ||
                groupedSwitches.count(entry.entry.number)) {
                continue;
            }
            placeSwitch(boardWithRoom(Group::Cabinet, kIoBoard, 1, 0), entry);
        }

        // 2. Every playfield board the coils need, before placing any, so that the load is
        // spread and the devices that fire in bursts can be dealt out across them.
        reserveBoardsForCoils();

        // 3. The groups that share a board, each on the emptiest board with room: a ball
        // rattling between three jet bumpers drains one driver board's capacitor faster than it
        // recharges, so they should not all end up on one.
        for (const CoGroup& group : groups) {
            const Group location = groupOf(switchByNumber(group.switches.front()).entry.location);
            const int board = boardWithRoom(location, kIoBoard,
                                            static_cast<int>(group.switches.size()),
                                            static_cast<int>(group.coils.size()));
            for (const int number : group.switches) {
                placeSwitch(board, switchByNumber(number));
            }
            for (const int number : group.coils) {
                placeCoil(board, coilByNumber(number));
            }
        }

        // 4. The other coils before the other switches: outputs are the scarcer resource.
        for (const PlannedCoil& coil : m_allCoils) {
            if (!m_placedCoils.count(coil.entry.number)) {
                placeCoil(boardForPlayfieldCoil(coil), coil);
            }
        }

        // 5. Optos on their own board type, matrix optos where the original harness puts them.
        placeOptoColumns();
        for (const PlannedSwitch& entry : m_allSwitches) {
            if (m_placedSwitches.count(entry.entry.number) || !entry.entry.opto) {
                continue;
            }
            placeSwitch(nearestBoardWithRoom(groupOf(entry.entry.location), kOptoBoard, 1, 0,
                                             entry.entry.position),
                        entry);
        }

        // 6. Everything else.
        for (const PlannedSwitch& entry : m_allSwitches) {
            if (m_placedSwitches.count(entry.entry.number)) {
                continue;
            }
            placeSwitch(nearestBoardWithRoom(groupOf(entry.entry.location), kIoBoard, 1, 0,
                                             entry.entry.position),
                        entry);
        }

        allocateStrings();
        nameBoards();
        reportBoardsCarryingNoDevices();
        reportMotors();
        reportHeld();
        if (m_positionsUsed > 0) {
            m_plan.note(text::message(
                QT_TRANSLATE_NOOP(
                    "ppucconfig::core",
                    "%1 device(s) had a position from the manual's location diagrams, so they "
                    "were put on the nearest board with room. Jet bumpers and slingshots are the "
                    "exception: those are spread across boards on purpose, whatever they are "
                    "near."),
                m_positionsUsed));
        }
        for (const Board& board : m_boards) {
            m_plan.boards.push_back({board.index, board.group, board.type, board.description});
        }
        return std::move(m_plan);
    }

private:
    // Every switch the wizard creates, the two of each flipper it makes up included: the button
    // and the end-of-stroke switch, at the numbers PinMAME reads.
    void expandSwitches()
    {
        for (const SwitchEntry& entry : m_devices.switches) {
            m_allSwitches.push_back({entry, SwitchRole::Switch, {}, 0, 0});
        }
        for (const FlipperEntry& flipper : m_devices.flippers) {
            // The button is cabinet hardware, but it is placed on a playfield board, beside the
            // windings it fires.
            SwitchEntry button;
            button.number = flipper.buttonSwitch;
            button.description = flipper.name + " Flipper Button";
            button.button = true;
            m_allSwitches.push_back({button, SwitchRole::FlipperButton, flipper.name, 0, 0});
            SwitchEntry eos;
            eos.number = flipper.eosSwitch;
            eos.description = flipper.name + " Flipper EOS";
            m_allSwitches.push_back({eos, SwitchRole::FlipperEos, flipper.name, 0, 0});
        }
    }

    // Every coil, with power and pulse times, the flipper windings resolved.
    void expandCoils()
    {
        for (const CoilEntry& entry : m_devices.coils) {
            const FlipperEntry* flipper = nullptr;
            bool isHold = false;
            for (const FlipperEntry& candidate : m_devices.flippers) {
                if (candidate.powerCoil == entry.number || candidate.holdCoil == entry.number) {
                    flipper = &candidate;
                    isHold = candidate.holdCoil == entry.number;
                }
            }
            PlannedCoil coil;
            coil.entry = entry;
            if (!flipper) {
                // A hold winding on its own (a trap door) gets no bound for the reason a
                // flipper's does not: it is wound to sit energised. Nor does a motor: the ROM
                // runs it until a position switch says it has arrived, which on Dirty Harry's
                // gun search takes about twenty seconds.
                const bool isMotor = entry.type == "motor";
                const bool unbounded = entry.holdWinding || isMotor;
                coil.power = isMotor && entry.voltage ? motorPowerFor(*entry.voltage)
                                                      : powerFor(entry.coilClass, entry.type);
                coil.maxPulseTime = unbounded ? 0 : kMaxPulseTimeMs;
                // One the ROM holds: a cautious kick, a quarter of the power after it, and a
                // bound that keeps a stuck output from cooking the coil. Meant to be tuned on
                // the machine.
                if (entry.held && !unbounded) {
                    coil.holdPowerActivationTime = kHeldKickMs;
                    coil.holdPower = kHeldHoldPower;
                    coil.maxPulseTime = kHeldMaxPulseTimeMs;
                }
                // A sling or a jet: its switch fires it on the board, for this long.
                coil.minPulseTime = !unbounded && entry.fastFlipSwitch ? kKickPulseTimeMs : 0;
                coil.holdWinding = entry.holdWinding;
                // A ROM moves its motors with no game running (Dirty Harry's gun search at boot),
                // and kicks balls: out of a lock after the game, into the trough, into Star Trek:
                // TNG's guns before the first one. Only what a switch fires on the board (a
                // sling, a jet) waits for the game, as the flippers do.
                coil.ignoreGameOn =
                    isMotor || (entry.type == "coil" && !entry.fastFlipSwitch);
                coil.stopSwitches = entry.endSwitches;
                coil.role = entry.holdWinding ? CoilRole::HoldWinding : CoilRole::Coil;
            } else {
                // The end-of-stroke switch cuts the power winding once the finger is up; never
                // the hold winding, which is what keeps it there.
                if (!isHold) {
                    coil.stopSwitches = {flipper->eosSwitch};
                }
                coil.power = isHold ? kFlipperHold : kFlipperPower;
                coil.maxPulseTime = isHold ? 0 : kFlipperPowerMaxPulseTimeMs;
                coil.holdWinding = isHold;
                coil.entry.fastFlipSwitch = flipper->buttonSwitch;
                coil.entry.location = kLocationPlayfield;
                coil.role = isHold ? CoilRole::FlipperHold : CoilRole::FlipperPower;
                coil.flipper = flipper->name;
            }
            m_allCoils.push_back(std::move(coil));
        }
    }

    const PlannedSwitch& switchByNumber(int number) const
    {
        for (const PlannedSwitch& entry : m_allSwitches) {
            if (entry.entry.number == number) {
                return entry;
            }
        }
        return m_allSwitches.front();
    }

    const PlannedCoil& coilByNumber(int number) const
    {
        for (const PlannedCoil& coil : m_allCoils) {
            if (coil.entry.number == number) {
                return coil;
            }
        }
        return m_allCoils.front();
    }

    bool hasSwitch(int number) const
    {
        return std::any_of(m_allSwitches.begin(), m_allSwitches.end(),
                           [&](const PlannedSwitch& entry) {
                               return entry.entry.number == number;
                           });
    }

    // Coils that must share a board with a switch, grouped: a fast-flip switch fires the coil on
    // the board, a stop switch cuts it there, and a flipper's two windings stay with their
    // end-of-stroke switch. Anything sharing a switch is one group.
    std::vector<CoGroup> coLocatedGroups() const
    {
        std::vector<std::pair<int, std::vector<int>>> needs;
        for (const PlannedCoil& coil : m_allCoils) {
            std::vector<int> wanted;
            if (coil.entry.fastFlipSwitch) {
                wanted.push_back(*coil.entry.fastFlipSwitch);
            }
            wanted.insert(wanted.end(), coil.stopSwitches.begin(), coil.stopSwitches.end());
            wanted.insert(wanted.end(), coil.entry.endSwitches.begin(),
                          coil.entry.endSwitches.end());
            if (!coil.flipper.empty()) {
                for (const PlannedSwitch& entry : m_allSwitches) {
                    if (entry.role == SwitchRole::FlipperEos && entry.flipper == coil.flipper) {
                        wanted.push_back(entry.entry.number);
                    }
                }
            }
            std::vector<int> unique;
            for (const int number : wanted) {
                if (hasSwitch(number) &&
                    std::find(unique.begin(), unique.end(), number) == unique.end()) {
                    unique.push_back(number);
                }
            }
            if (!unique.empty()) {
                needs.emplace_back(coil.entry.number, std::move(unique));
            }
        }

        std::vector<CoGroup> groups;
        for (const auto& [coilNumber, switchNumbers] : needs) {
            CoGroup merged{switchNumbers, {coilNumber}};
            std::vector<CoGroup> kept;
            for (CoGroup& group : groups) {
                const bool shares = std::any_of(
                    group.switches.begin(), group.switches.end(), [&](int number) {
                        return std::find(merged.switches.begin(), merged.switches.end(),
                                         number) != merged.switches.end();
                    });
                if (!shares) {
                    kept.push_back(std::move(group));
                    continue;
                }
                std::vector<int> switches = group.switches;
                for (const int number : merged.switches) {
                    if (std::find(switches.begin(), switches.end(), number) == switches.end()) {
                        switches.push_back(number);
                    }
                }
                std::vector<int> coils = group.coils;
                coils.insert(coils.end(), merged.coils.begin(), merged.coils.end());
                merged = {std::move(switches), std::move(coils)};
            }
            kept.push_back(std::move(merged));
            groups = std::move(kept);
        }
        return groups;
    }

    int addBoard(Group group, const std::string& type)
    {
        Board board;
        board.index = static_cast<int>(m_boards.size()) + 1;
        board.group = group;
        board.type = type;
        board.freeInputs = connectorPins(type, model::PinRole::Input);
        board.freeOutputs = connectorPins(type, model::PinRole::Output);
        m_boards.push_back(std::move(board));
        return m_boards.back().index;
    }

    Board& board(int index) { return m_boards[static_cast<std::size_t>(index - 1)]; }

    // The emptiest board of the group and type with room, or a new one. Emptiest rather than
    // first: the board count is the same minimum either way, and every board keeps the same
    // headroom for the device somebody adds later.
    int boardWithRoom(Group group, const std::string& type, int inputs, int outputs)
    {
        int best = 0;
        int bestFree = -1;
        for (const Board& candidate : m_boards) {
            if (candidate.group != group || candidate.type != type ||
                static_cast<int>(candidate.freeInputs.size()) < inputs ||
                static_cast<int>(candidate.freeOutputs.size()) < outputs) {
                continue;
            }
            // Outputs are the scarcer, so they decide when both are wanted.
            const int free = static_cast<int>(outputs > 0 ? candidate.freeOutputs.size()
                                                          : candidate.freeInputs.size());
            if (free > bestFree) {
                best = candidate.index;
                bestFree = free;
            }
        }
        return best > 0 ? best : addBoard(group, type);
    }

    // The board of the group and type nearest the device, for devices that sit still. Falls
    // back to boardWithRoom() whenever proximity cannot decide, which without location pages is
    // always. Not used for fast-flip coils: jets are inches apart, and nearest would put all
    // three on one board.
    int nearestBoardWithRoom(Group group, const std::string& type, int inputs, int outputs,
                             const std::optional<Point>& position)
    {
        if (position) {
            int best = 0;
            double bestDistance = 0.0;
            for (const Board& candidate : m_boards) {
                if (candidate.group != group || candidate.type != type ||
                    static_cast<int>(candidate.freeInputs.size()) < inputs ||
                    static_cast<int>(candidate.freeOutputs.size()) < outputs) {
                    continue;
                }
                const std::optional<Point> middle = centre(candidate.positions);
                if (!middle) {
                    continue;
                }
                const double d = distance(*position, *middle);
                if (best == 0 || d < bestDistance) {
                    best = candidate.index;
                    bestDistance = d;
                }
            }
            if (best > 0) {
                return best;
            }
        }
        return boardWithRoom(group, type, inputs, outputs);
    }

    // Only a coil without a fast-flip switch can be driven from elsewhere; that covers every
    // flipper winding, since both are fired by the button.
    static bool isRelocatable(const PlannedCoil& coil) { return !coil.entry.fastFlipSwitch; }

    // Creates the playfield boards the remaining coils need, counting spare cabinet outputs
    // first: a board under a playfield costs space that is not there, a spare output a wire.
    void reserveBoardsForCoils()
    {
        int remaining = 0;
        int relocatable = 0;
        for (const PlannedCoil& coil : m_allCoils) {
            if (m_placedCoils.count(coil.entry.number) ||
                groupOf(coil.entry.location) != Group::Playfield) {
                continue;
            }
            ++remaining;
            if (isRelocatable(coil)) {
                ++relocatable;
            }
        }
        if (remaining < 1) {
            return;
        }
        int free = 0;
        int borrowable = 0;
        for (const Board& candidate : m_boards) {
            if (candidate.type != kIoBoard) {
                continue;
            }
            (candidate.group == Group::Playfield ? free : borrowable) +=
                static_cast<int>(candidate.freeOutputs.size());
        }
        const int perBoard =
            static_cast<int>(connectorPins(kIoBoard, model::PinRole::Output).size());
        if (perBoard < 1) {
            return;
        }
        const int borrowed = std::min({borrowable, relocatable, std::max(0, remaining - free)});
        const int needed = std::max(0, remaining - free - borrowed);
        for (int i = 0; i < (needed + perBoard - 1) / perBoard; ++i) {
            addBoard(Group::Playfield, kIoBoard);
        }
    }

    // A board for one playfield coil: playfield boards first, a spare cabinet output only when
    // none has room and the coil can stand the wire run.
    int boardForPlayfieldCoil(const PlannedCoil& coil)
    {
        for (const Board& candidate : m_boards) {
            if (candidate.group == Group::Playfield && candidate.type == kIoBoard &&
                !candidate.freeOutputs.empty()) {
                return nearestBoardWithRoom(Group::Playfield, kIoBoard, 0, 1, coil.entry.position);
            }
        }
        if (isRelocatable(coil)) {
            for (const Board& candidate : m_boards) {
                if (candidate.group == Group::Cabinet && candidate.type == kIoBoard &&
                    !candidate.freeOutputs.empty()) {
                    m_plan.note(text::message(
                        QT_TRANSLATE_NOOP(
                            "ppucconfig::core",
                            "\"%1\" (coil %2) is driven from board %3 in the cabinet, using an "
                            "output that was going spare. Run the wires to the playfield rather "
                            "than adding a board: it has no fast-flip switch, so nothing is "
                            "waiting on it locally."),
                        coil.entry.description, coil.entry.number, candidate.index));
                    return candidate.index;
                }
            }
        }
        return boardWithRoom(Group::Playfield, kIoBoard, 0, 1);
    }

    void rememberPosition(Board& target, const std::optional<Point>& position)
    {
        if (position) {
            target.positions.push_back(*position);
            ++m_positionsUsed;
        }
    }

    void noteNoPin(const Board& target, const char* pattern, int number)
    {
        m_plan.note(text::message(pattern, number, target.index));
    }

    void placeSwitch(int index, PlannedSwitch entry, std::optional<int> pin = std::nullopt)
    {
        Board& target = board(index);
        if (pin) {
            target.freeInputs.erase(
                std::remove(target.freeInputs.begin(), target.freeInputs.end(), *pin),
                target.freeInputs.end());
        } else if (!target.freeInputs.empty()) {
            pin = target.freeInputs.front();
            target.freeInputs.erase(target.freeInputs.begin());
        } else {
            noteNoPin(target,
                      QT_TRANSLATE_NOOP(
                          "ppucconfig::core",
                          "Switch %1 got no pin: board %2 has none left. Give it one by hand."),
                      entry.entry.number);
        }
        rememberPosition(target, entry.entry.position);
        entry.board = index;
        entry.pin = pin.value_or(0);
        m_placedSwitches.insert(entry.entry.number);
        m_plan.switches.push_back(std::move(entry));
    }

    void placeCoil(int index, PlannedCoil coil)
    {
        Board& target = board(index);
        int pin = 0;
        if (!target.freeOutputs.empty()) {
            pin = target.freeOutputs.front();
            target.freeOutputs.erase(target.freeOutputs.begin());
        } else {
            noteNoPin(target,
                      QT_TRANSLATE_NOOP(
                          "ppucconfig::core",
                          "Coil %1 got no pin: board %2 has none left. Give it one by hand."),
                      coil.entry.number);
        }
        rememberPosition(target, coil.entry.position);
        coil.board = index;
        coil.pin = pin;
        m_placedCoils.insert(coil.entry.number);
        m_plan.coils.push_back(std::move(coil));
    }

    // Matrix optos by column and row, as the original board takes them. Opto_16 takes the
    // connectors of the WPC 16-opto board (A-16998.1), which serves two matrix columns: row n of
    // the first on input n, row n of the second on input 8 + n. So each column gets half an
    // Opto_16, lower column first, and each switch the input of its row; packed in list order,
    // every opto would land on an input its harness wire does not reach.
    void placeOptoColumns()
    {
        const std::vector<int> inputs = connectorPins(kOptoBoard, model::PinRole::Input);
        for (int pin = 1; pin <= 16; ++pin) {
            if (std::find(inputs.begin(), inputs.end(), pin) == inputs.end()) {
                return;
            }
        }
        // Group, in the order first seen, to column to its switches.
        std::vector<std::pair<Group, std::map<int, std::vector<const PlannedSwitch*>>>> columns;
        for (const PlannedSwitch& entry : m_allSwitches) {
            if (m_placedSwitches.count(entry.entry.number) || !entry.entry.opto) {
                continue;
            }
            const int column = entry.entry.number / 10;
            const int row = entry.entry.number % 10;
            if (column < 1 || column > 8 || row < 1 || row > 8) {
                continue;
            }
            const Group group = groupOf(entry.entry.location);
            auto it = std::find_if(columns.begin(), columns.end(),
                                   [&](const auto& item) { return item.first == group; });
            if (it == columns.end()) {
                columns.push_back({group, {}});
                it = std::prev(columns.end());
            }
            it->second[column].push_back(&entry);
        }
        for (const auto& [group, byColumn] : columns) {
            for (const auto& [column, switches] : byColumn) {
                const auto [index, firstPin] = freeOptoHalf(group);
                for (const PlannedSwitch* entry : switches) {
                    placeSwitch(index, *entry, firstPin + entry->entry.number % 10 - 1);
                }
            }
        }
    }

    // An Opto_16 of the group with eight consecutive free inputs, or a new one.
    std::pair<int, int> freeOptoHalf(Group group)
    {
        for (const Board& candidate : m_boards) {
            if (candidate.group != group || candidate.type != kOptoBoard) {
                continue;
            }
            for (const int firstPin : {1, 9}) {
                bool free = true;
                for (int pin = firstPin; pin < firstPin + 8; ++pin) {
                    free = free && std::find(candidate.freeInputs.begin(),
                                             candidate.freeInputs.end(),
                                             pin) != candidate.freeInputs.end();
                }
                if (free) {
                    return {candidate.index, firstPin};
                }
            }
        }
        return {addBoard(group, kOptoBoard), 1};
    }

    // LED strings: one per role under the playfield, one for the cabinet with every role it
    // has. The role is each LED's, so a string can mix them, which the cabinet needs: a start
    // button lamp, backbox GI and always-on illumination would cost three boards otherwise. The
    // cabinet string is made even when the manual lists nothing for it; a cabinet always has
    // some lights, the matrices just do not describe them.
    void allocateStrings()
    {
        using Leds = std::vector<std::pair<LedRole, std::vector<const LedEntry*>>>;
        Leds playfield;
        Leds cabinet;
        for (const auto& [role, entries] :
             {std::pair{LedRole::Lamp, &m_devices.lamps},
              std::pair{LedRole::Flasher, &m_devices.flashers},
              std::pair{LedRole::Gi, &m_devices.gi}}) {
            for (const LedEntry& led : *entries) {
                Leds& target = groupOf(led.location) == Group::Playfield ? playfield : cabinet;
                if (target.empty() || target.back().first != role) {
                    target.push_back({role, {}});
                }
                target.back().second.push_back(&led);
            }
        }
        for (const auto& [role, label] : {std::pair{LedRole::Lamp, "Lamps"},
                                          std::pair{LedRole::Flasher, "Flashers"},
                                          std::pair{LedRole::Gi, "GI"}}) {
            for (const auto& entries : playfield) {
                if (entries.first == role) {
                    buildString(label, Group::Playfield, {entries});
                }
            }
        }
        buildString("Cabinet", Group::Cabinet, cabinet);
        reportFlasherLeds();
        if (cabinet.empty()) {
            m_plan.note(text::message(QT_TRANSLATE_NOOP(
                "ppucconfig::core",
                "The cabinet string was created empty: nothing in the input is marked as "
                "being in the cabinet or backbox. Add the LEDs that are there anyway - start "
                "and buy-in button lamps, coin return button lights, backbox illumination - "
                "numbering anything outside the lamp matrix from 100.")));
        }

        std::vector<std::string> byPath;
        std::vector<std::string> byList;
        for (const PlannedString& string : m_plan.strings) {
            if (string.leds.empty()) {
                continue;
            }
            (string.orderedByPosition ? byPath : byList).push_back(string.label);
        }
        auto joined = [](const std::vector<std::string>& labels) {
            std::vector<text::Message> items;
            for (const std::string& label : labels) {
                items.push_back(text::literal(label));
            }
            return text::andList(items);
        };
        if (!byPath.empty()) {
            m_plan.note(text::message(
                QT_TRANSLATE_NOOP(
                    "ppucconfig::core",
                    "The %1 string(s) are ordered along a path from the bottom left through the "
                    "positions in the manual, nearest to nearest. That is a guess at how the "
                    "string runs, not the wiring itself."),
                joined(byPath)));
        }
        if (!byList.empty()) {
            m_plan.note(text::message(
                QT_TRANSLATE_NOOP(
                    "ppucconfig::core",
                    "The %1 string(s) are in the order the LEDs were listed, because not all of "
                    "them have a position. Reorder them to match how the string actually runs."),
                joined(byList)));
        }
    }

    // How many LEDs each flasher got: a guess, as the manual has a bulb where the machine gets
    // a few LEDs.
    void reportFlasherLeds()
    {
        if (m_devices.flashers.empty()) {
            return;
        }
        std::map<int, int> byCount;
        for (const LedEntry& flasher : m_devices.flashers) {
            ++byCount[flasher.leds];
        }
        if (byCount.size() == 1 && byCount.begin()->first == kFlasherLeds) {
            m_plan.note(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "Every flasher got %1 LEDs in its string, all switched by its "
                                  "number. A flasher dome or insert takes 3 to 5; add or remove "
                                  "LEDs to match the machine."),
                kFlasherLeds));
            return;
        }
        m_plan.note(text::message(
            QT_TRANSLATE_NOOP("ppucconfig::core",
                              "Each flasher got the LEDs the input gives it (%1 where it gives "
                              "none), all switched by its number. Add or remove LEDs to match "
                              "the machine."),
            kFlasherLeds));
    }

    void buildString(const std::string& label, Group group,
                     const std::vector<std::pair<LedRole, std::vector<const LedEntry*>>>& byRole)
    {
        // A board of the group whose LED connector is free, or a new one: a string in the
        // cabinet driven from under the playfield is a data wire across the machine.
        int index = 0;
        for (const Board& candidate : m_boards) {
            if (candidate.group == group && !candidate.ledUsed &&
                !connectorPins(candidate.type, model::PinRole::Led).empty()) {
                index = candidate.index;
                break;
            }
        }
        if (index == 0) {
            index = addBoard(group, kIoBoard);
        }
        Board& target = board(index);
        target.ledUsed = true;

        std::vector<std::pair<LedRole, const LedEntry*>> flat;
        for (const auto& [role, entries] : byRole) {
            for (const LedEntry* led : entries) {
                flat.emplace_back(role, led);
            }
        }
        const bool allPositioned =
            !flat.empty() && std::all_of(flat.begin(), flat.end(),
                                         [](const auto& led) { return led.second->position; });
        if (allPositioned) {
            flat = orderAlongString(std::move(flat));
        }

        PlannedString string;
        string.label = label;
        string.board = index;
        const std::vector<int> ledPins = connectorPins(target.type, model::PinRole::Led);
        string.pin = ledPins.empty() ? 0 : ledPins.front();
        string.orderedByPosition = allPositioned;
        int position = 0;
        for (const auto& [role, led] : flat) {
            // A flasher's LEDs sit next to each other in the string, all on its number.
            for (int part = 1; part <= led->leds; ++part) {
                const std::string description =
                    led->leds > 1 ? led->description + " " + std::to_string(part)
                                  : led->description;
                string.leds.push_back({led->number, description, role, position++, led->position});
            }
        }
        m_plan.strings.push_back(std::move(string));
    }

    // A WS2812 string is one run of wire, and matrix order says nothing about where a lamp is.
    // With every LED positioned, walking nearest to nearest from the bottom left approximates
    // the path somebody would lay the string along: not the real wiring, but closer to it.
    static std::vector<std::pair<LedRole, const LedEntry*>> orderAlongString(
        std::vector<std::pair<LedRole, const LedEntry*>> remaining)
    {
        std::vector<std::pair<LedRole, const LedEntry*>> ordered;
        Point current{0.0, 0.0};
        while (!remaining.empty()) {
            std::size_t best = 0;
            double bestDistance = 0.0;
            for (std::size_t i = 0; i < remaining.size(); ++i) {
                const double d = distance(current, *remaining[i].second->position);
                if (i == 0 || d < bestDistance) {
                    best = i;
                    bestDistance = d;
                }
            }
            current = *remaining[best].second->position;
            ordered.push_back(remaining[best]);
            remaining.erase(remaining.begin() + static_cast<std::ptrdiff_t>(best));
        }
        return ordered;
    }

    // Boards are named after their group, numbered within it.
    void nameBoards()
    {
        int playfield = 0;
        int cabinet = 0;
        for (Board& candidate : m_boards) {
            const bool isCabinet = candidate.group == Group::Cabinet;
            const int number = isCabinet ? ++cabinet : ++playfield;
            candidate.description = std::string(isCabinet ? "Cabinet " : "Playfield ") +
                                    std::to_string(number) + " (" + candidate.type + ")";
        }
    }

    // Every board has one LED connector, so a string can need a board of its own; worth saying
    // rather than leaving it to be found under the playfield.
    void reportBoardsCarryingNoDevices()
    {
        std::set<int> carrying;
        for (const PlannedSwitch& entry : m_plan.switches) {
            carrying.insert(entry.board);
        }
        for (const PlannedCoil& coil : m_plan.coils) {
            carrying.insert(coil.board);
        }
        for (const Board& candidate : m_boards) {
            if (carrying.count(candidate.index)) {
                continue;
            }
            m_plan.note(text::message(
                QT_TRANSLATE_NOOP(
                    "ppucconfig::core",
                    "Board %1 (\"%2\") carries no switches or coils - it is there for its LED "
                    "connector, since each board has only one. Moving those LEDs onto another "
                    "string would save a board."),
                candidate.index, candidate.description));
        }
    }

    // What is left to decide by hand for each motor: whether it needs a stall guard, and
    // whether end switches are right for it.
    void reportMotors()
    {
        for (const PlannedCoil& coil : m_plan.coils) {
            if (coil.entry.type != "motor") {
                continue;
            }
            const text::Message head =
                coil.entry.voltage
                    ? text::message(
                          QT_TRANSLATE_NOOP("ppucconfig::core",
                                            "\"%1\" (coil %2) is a %3 V motor, driven at %4 of "
                                            "255 on the %5 V coil rail. Check the voltage on the "
                                            "machine before it runs."),
                          coil.entry.description, coil.entry.number, *coil.entry.voltage,
                          coil.power, kCoilRailVolts)
                    : text::message(
                          QT_TRANSLATE_NOOP(
                              "ppucconfig::core",
                              "\"%1\" (coil %2) is a motor, driven at %3 of 255 for a "
                              "low-voltage motor on a high-voltage rail: the manual gives no "
                              "voltage. Measure it on the machine and set the power."),
                          coil.entry.description, coil.entry.number, coil.power);
            if (!coil.entry.endSwitches.empty()) {
                std::vector<text::Message> ends;
                for (const int end : coil.entry.endSwitches) {
                    ends.push_back(text::literal(std::to_string(end)));
                }
                m_plan.note(text::message(
                    QT_TRANSLATE_NOOP(
                        "ppucconfig::core",
                        "%1 Switches %2 stop it on board %3 and keep it from starting while one "
                        "is closed. That is right only if nothing else stops it: a motor the ROM "
                        "drives could never leave a closed switch again."),
                    head, text::andList(ends), coil.board));
            } else {
                m_plan.note(text::message(
                    QT_TRANSLATE_NOOP(
                        "ppucconfig::core",
                        "%1 It has no maximum pulse time, because the ROM ends each run from its "
                        "position switches, and a run can be long: Dirty Harry's gun search takes "
                        "about twenty seconds. For a guard against a stalled motor, time the "
                        "longest run and set a maximum pulse time above it."),
                    head));
            }
        }
    }

    // The coils the ROM holds: cautious values, to be tuned on the machine.
    void reportHeld()
    {
        for (const PlannedCoil& coil : m_plan.coils) {
            if (coil.holdPower == 0) {
                continue;
            }
            m_plan.note(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "\"%1\" (coil %2) is held: full power for %3 ms, then %4 of "
                                  "255, for at most %5 ms. Cautious values: watch it on the "
                                  "machine and set the kick, the hold and the bound it needs."),
                coil.entry.description, coil.entry.number, coil.holdPowerActivationTime,
                coil.holdPower, coil.maxPulseTime));
        }
    }

    const DeviceData& m_devices;
    std::vector<PlannedSwitch> m_allSwitches;
    std::vector<PlannedCoil> m_allCoils;
    std::vector<Board> m_boards;
    std::set<int> m_placedSwitches;
    std::set<int> m_placedCoils;
    int m_positionsUsed = 0;
    Plan m_plan;
};

} // namespace

Plan allocateHardware(const DeviceData& devices)
{
    return Allocator(devices).run();
}

} // namespace ppucconfig::wizard
