# The boards on the bus — concept

Status: **agreed** (maintainer, 2026-12-20: ppuc-bus in ppuc, the pins moved, the allow boxes
off on every open, 100 ms / 30 ms / one coil at a time) and **built** (steps 1 to 3; step 4
waits). The user's handbook is `handbook/en/15-boards.md`.

The config tool talks to real IO boards through a USB-RS485 adapter (250000 baud), or to
io-boards' board simulator (`sim:<socket>`), to see which boards answer, update their firmware,
try out switches, coils, lamps and LEDs, and compare what it finds with the project.

## 1. What exists

**Protocol (io-boards, `ppuc/docs/V2_PROTOCOL.md` §7).** The admin channel (`kFrameAdmin`) works
without a session: version query/report (firmware version, admin protocol, capabilities, board
type, build id), stats (transport counters, high-power gate, reset cause), diagnostics (firmware
0.5.7+), and the update sequence Begin → Chunk×N (256 bytes, each acknowledged) → Commit →
Result. The board turns its outputs off on Begin, stages the image in LittleFS, checks the CRC
and only then hands it to the OTA bootloader. Addresses 0…7 (`kMaxBoards`).

**libppuc.** `RS485Comm` has everything per board: `QueryBoardVersion(board)`,
`QueryBoardStats(board)`, `QueryBoardDiagnostics(board)`, `UpdateBoardFirmware(board, type,
image, size, progress)` (which asks the board's type again right before the first byte and
refuses another type). The public `PPUC` class only asks *configured* boards
(`QueryBoardVersions()` etc.), so a scan without a game is not possible through it today.
`BusTransport` opens a serial port or `sim:<socket>`.

**ppuc.** The update policy lives in `ppuc.cpp`, not in a library: `FindNewestFirmwareImage()`
(names `<type>-<x.y.z>[+<build id>].uf2` in `--firmware-path`), `FirmwareIsOutOfDate()` (newer
always; older only with `AllowFirmwareDowngrade`; same version with another build id only with
`AllowDevFirmwareUpdate`; build id 0 never differs), `FirmwareUpdateBlockedReason()` (board
types not validated on hardware need `--allow-unvalidated-firmware-update`), and
`PerformFirmwareUpdates()`. The UF2 reader is `ppuc/src/Uf2Image.*` (RP2040 family check,
contiguous payload). It all runs once, at startup, inside ppuc-pinmame, before configuration.
ppuc's build puts the images into `ppuc/firmware/` and the simulator into `ppuc/sim/`.

**Simulator (io-boards `sim/`).** Answers version, stats and diagnostics like a board. An update
is taken in order and discarded; Commit reboots the board with the reset cause "firmware update"
into the same firmware (so the version does not change). `--boards 0:IO_16_8_1,1:Opto_16` runs
boards without a game; `--absent` leaves one out.

**config-tool-qt.** Everything on the bus goes through other programs: `Run` starts
ppuc-pinmame (`-s <port>` on the boards, `--bench`, `--no-serial`), `SimulatorSession` starts
ppuc-io-sim and, once it listens, ppuc-pinmame with `-s sim:<socket>`, and reads the state API
into `sim::MachineState` for the Virtual Machine. `serialPorts()` lists the adapters.
`libppuc-check` is libppuc built into a process of its own so that its yaml-cpp never meets the
core's; it is not packaged.

## 2. Linking libppuc, or driving a ppuc program

| | link libppuc into the tool | helper built in config-tool-qt | **`ppuc-bus`, a ppuc program** |
|---|---|---|---|
| yaml-cpp of libppuc beside the core's | in one process (the reason libppuc-check is separate) | separate | separate |
| a hang or crash on the bus | takes the editor and unsaved work with it | only the helper | only the helper |
| update policy and UF2 reader | copied from ppuc | copied from ppuc | **the same code as ppuc-pinmame** |
| shipped | needs libppuc's dependencies in the tool's package | needs a libppuc checkout to build, like libppuc-check, which is not packaged | **in ppuc's package, beside ppuc-pinmame and ppuc-io-sim**, which the tool finds already |
| tested by | config-tool-qt | config-tool-qt | ppuc's CI against the simulator, and config-tool-qt's widget tests |
| usable at the cabinet without the tool | no | no | yes (`ppuc-bus scan -s /dev/ttyUSB0`) |

**Recommendation: `ppuc-bus`**, a small program in the ppuc repository, linked against libppuc
like ppuc-pinmame, that the tool drives over stdin/stdout with one JSON object per line. The
firmware policy moves out of `ppuc.cpp` into `ppuc/src/FirmwarePolicy.{h,cpp}`, which
ppuc-pinmame and ppuc-bus both use, so "what may be flashed" has one answer. The cost is the pin
chain: libppuc needs a small public addition (below), and the tool needs a ppuc built with it.

Not chosen: giving ppuc-pinmame a control channel. It needs a game and a ROM or Lua to start,
pulls in PinMAME, SDL and the media stack, and its startup already flashes by policy; a bus
utility that runs without a game would only be hidden inside it.

## 3. The pieces

### libppuc (public API, no protocol change)

- `PPUC::OpenBus()` / `CloseBus()`: the transport only, no configuration, no session, nothing
  sent but admin frames.
- `PPUC::ScanBoards(timeoutMs)`: asks addresses 0…7 one at a time (short timeout, one retry for
  the silent ones), returns a `PPUCBoardVersion` per address; `QueryBoardStats(board)`,
  `QueryBoardDiagnostics(board)` and `UpdateBoardFirmware()` for a single address work on an
  open bus.
- Tests in `tests/test_simulator.cpp`: scan finds the simulator's boards with type and version,
  an absent board is `responded == false`, a transfer completes and the board comes back with
  reset cause "firmware update".

### ppuc: `ppuc-bus`

```
ppuc-bus -s <port|sim:socket> [--json]        # the tool runs it like this
ppuc-bus -s <port> scan | stats | diagnostics  # by hand, text output
ppuc-bus -s <port> update --firmware-path firmware [--allow-...]
```

Commands (one JSON line each; every answer carries the request's `id`):

| Command | Does |
|---|---|
| `scan` | version report of every address: board, type, firmware, build id, capabilities, admin protocol |
| `stats`, `diagnostics` | counters, high-power gate (power, coin door), last reset cause, named diagnostics fields |
| `plan {firmwarePath \| image, allowDowngrade, allowDev, allowUnvalidated}` | per board: the image it would get and why, or why not (up to date, no image, older, same build, type not validated on hardware, no answer, image for another type) |
| `update {board, image, …same flags}` | the plan for that board re-checked, then the transfer: `progress` events, `updated` with the result, then waits for the board to come back and reports its new version and reset cause |
| `bench {gameFolder}` | loads the game folder's `io-boards.yaml`, checks board types (`BoardTypeCheck`), configures the boards and starts the runtime loop; `switch` events from then on |
| `coil {number, pulseMs}` | one pulse, see the limits below |
| `lamp {number, on}`, `lampColor {number, rgb \| configured}`, `gi {string, level, rgb}` | lamps, RGB inserts and GI strings |
| `allOff`, `close` | outputs off; end the session and close the port |

Bench safety, in ppuc-bus itself and not only in the window:

- A coil is only ever pulsed, never held. The pulse is the coil's configured `maxPulseTime`, or
  the requested time if shorter, and never more than 100 ms; a coil without `maxPulseTime`
  gets 30 ms. The board cuts it again by its own `maxPulseTime` (and after 1000 ms without one).
- One pulse per coil per 500 ms; at most one coil on at a time.
- Everything off on `allOff`, `close`, a closed stdin (the tool died) and on exit.
- Coin door open or high power off is reported (the board's gate), not worked around.

Moving `FirmwareIsOutOfDate`, `FindNewestFirmwareImage`, `FirmwareUpdateBlockedReason` and the
board-type check into `FirmwarePolicy`/`BoardTypeCheck.h` is a refactoring of ppuc-pinmame with
its existing tests (`ppuc_tests`); `ppuc_sim_smoke` gets a `ppuc-bus` scan and update step.
ppuc's package ships `ppuc-bus` beside `ppuc-pinmame`.

### config-tool-qt

- `findBusTool()` in `Run.*`: the setting `run/busTool`, else beside ppuc-pinmame, else on the
  PATH (as `findBoardSimulator()`).
- `app/BusSession.*`: the client of ppuc-bus (a `QProcess`, JSON lines in and out, requests with
  ids, signals per event). The only code in the tool that talks to the bus. For `sim:` it starts
  ppuc-io-sim through the existing `SimulatorSession` (no ppuc-pinmame) with the project's
  `io-boards.yaml`, or with `--boards` when no project is open.
- `core/bus/` (no Qt): the parsing of ppuc-bus's answers into structs, and `compareBoards()`,
  the comparison with the project (below). Unit tests in `ppuc_config_tests`.
- **Boards window** (`Run → Boards…`), one connection bar and four tabs:
  - *Connection bar*: port (the adapters from `serialPorts()`, "Board simulator", or typed),
    Connect/Disconnect, state. While connected the port belongs to the window; Run on the boards
    disconnects it first.
  - *Boards*: a row per address 0…7: type, firmware version, build id, capabilities, last reset
    cause, high-power gate, counters; Diagnostics shows the named fields. Rescan.
  - *Firmware*: source = ppuc's `firmware/` folder (beside ppuc-pinmame, or chosen) or one
    chosen `.uf2` (its name must parse as `<type>-<version>[+<build>].uf2`; a file that does not
    is refused, since the type decides what it may be sent to). The plan per board with its
    reason, checkboxes *Allow older firmware*, *Allow another build of the same version*, *Allow
    board types not validated on hardware* (off every time the window opens; the project's
    `ppuc.ini` keys stay ppuc-pinmame's startup behaviour). Update selected / Update all, a
    progress bar per board, "do not power off" while it runs, the new version afterwards.
    Boards are flashed one after the other.
  - *Bench*: needs an open project; starts `bench` with the generated game folder. The
    project's switches (live, last change), coils (Pulse with the limit shown), lamps (on/off),
    LED lamps (colour), GI strings. Names and numbers come from the components.
  - *Compare*: the project's boards against the scan: present / missing / not configured /
    type differs / `virtual` (expected silent) / firmware older than the image ppuc ships /
    firmware too old for what the project uses (GI programs 0.5.9, fast-flip switching 0.5.10,
    lamp colours 0.5.11, diagnostics 0.5.7). Each finding is also an issue in the project's
    Issues list while the window is connected, and links to the board's component.

### Shared with the Virtual Machine and Run

- One port list (`serialPorts()` plus "Board simulator") for Run and the Boards window.
- `SimulatorSession` starts the simulator for both; the Boards window adds no second way.
- The Virtual Machine's *bench test* mode can later run `ppuc-bus bench` instead of
  ppuc-pinmame's coil test, so the Bench tab and the VM drive the simulator with the very code
  that drives the cabinet. That touches `VirtualMachineWindow.*`, which another session is
  changing, and is a second step agreed with it, not part of the first.

## 4. Tests

Run against `ppuc-io-sim` (`../ppuc/sim/` or `PPUC_IO_SIM`) and `ppuc-bus`; skipped with a
message when either is missing, as the Virtual Machine's tests do.

- core: parsing every ppuc-bus answer; `compareBoards()` for each finding.
- widget, simulator `--boards 0:IO_16_8_1,1:Opto_16,2:IO_16x8_matrix`:
  - scan shows three boards with type and version; `--absent 1` shows address 1 silent;
  - Firmware with a generated RP2040 `.uf2` named one version up: plan says update for the
    matching type, "no image" for the others, "not validated" for `IO_16x8_matrix` until the
    box is ticked; Update reaches 100 % and the board comes back with reset cause "firmware
    update"; an image named one version down needs the downgrade box; a file name that does not
    parse is refused;
  - Bench with a fixture game: a switch closed through the simulator's state API shows as
    closed; Pulse makes the simulator report the coil pin on and off again within the limit; a
    requested 1000 ms pulse is cut to the limit; disconnect turns everything off;
  - Compare: missing board, a type that differs, an unconfigured board.
- ppuc: `ppuc_tests` for `FirmwarePolicy`; `ppuc_sim_smoke` runs `ppuc-bus scan` and an update.

## 5. Only at the cabinet

The simulator discards the image and reboots into the same firmware, has no USB adapter, no
coils and no flash. To be checked by hand:

1. The adapter appears in the port list (macOS `cu.usbserial*`, Linux `ttyUSB*`, permission
   `dialout`), and a scan finds every board at 250000 baud.
2. A real update of an `IO_16_8_1` and an `Opto_16`: duration, the new version and build id
   afterwards, the machine still starting a game.
3. Pulling the USB cable during an update: the board keeps its old firmware; the next update
   works.
4. Bench: a coil pulse with high power on, a coil with the coin door open (the gate refuses), a
   lamp, an RGB insert colour, a GI string.
5. ppuc-pinmame on the same port after closing the Boards window.

## 6. Order of work

1. libppuc: `OpenBus`/`ScanBoards`, tests on the simulator. Then ppuc's `LIBPPUC_SHA`.
2. ppuc: `FirmwarePolicy`, `ppuc-bus`, packaging, smoke test, HANDBOOK/STACK/V2_PROTOCOL notes.
3. config-tool-qt: `core/bus`, `BusSession`, Boards window (Boards, Firmware, Compare, then
   Bench), tests, handbook chapter (en, de), translations, CHANGELOG, status.md, AGENTS.md.
4. Later, with the Virtual Machine's session: its bench mode on `ppuc-bus`.

## 7. Questions

1. `ppuc-bus` in ppuc (recommended), or a helper built inside config-tool-qt?
2. May the pins move: libppuc's change into ppuc's `LIBPPUC_SHA`?
3. Update flags always off when the window opens (recommended), or taken from the project's
   `ppuc.ini`?
4. Coil limit: 100 ms at most, 30 ms without `maxPulseTime`, one coil at a time — right?
