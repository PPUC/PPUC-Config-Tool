# Boards

`Run -> Boards...` talks to the IO boards themselves: through a USB-RS485 adapter at the
cabinet, or on the board simulator at the desk.

It shows which boards answer and what they run. It updates their firmware, tries out switches,
coils, lamps and LEDs, and compares the boards with the project's.

## What it needs

- **ppuc-bus**, a program that comes with ppuc. It is found beside ppuc-pinmame, so choose
  ppuc-pinmame in Settings, under Run.
- **For the simulator**, `ppuc-io-sim`, as for the [Virtual Machine](14-virtual-machine.md).
- **A project** for the bench and the comparison. Scanning and updating need none.

## Connecting

1. Choose the **port**:
   - the adapter's serial port (`/dev/cu.usbserial...` on macOS, `/dev/ttyUSB0` on Linux,
     `COM3` on Windows);
   - or **Board simulator**: it runs the project's boards, or two boards without a project.
2. `Connect`. The window scans the bus at once.

**One program on the port.** While the window is connected, nothing else can use the adapter.
`Run -> Play With ppuc-pinmame...` on the boards disconnects the window first.

**On Linux** the user needs access to the adapter (the group `dialout`).

## Boards

Every address that answers, with:

- **its type** (`IO_16_8_1`, `Opto_16`, ...; "not validated" when the type never ran on real
  hardware),
- **its firmware** version and build,
- **why it last started** (power on, watchdog, firmware update, ...),
- **its gate**: whether high power is on and the coin door closed,
- **its counters**: frames received, CRC errors.

`Diagnostics` shows the selected board's own counters (firmware 0.5.7 or later).

## Firmware

**Where the images come from.**

- **A folder**: the newest image of each type in it. By default ppuc's `firmware/` folder, the
  images ppuc was built with.
- **One file**: its name must say the type and version, `IO_16_8_1-0.5.12.uf2`. Any other name
  is refused, because the type decides which board the image may go to.

`Check` shows what an update would do to each board:

| | |
|---|---|
| **will be updated** | the image is newer |
| **up to date** | nothing to do |
| **no image for its type** | the folder has none |
| **runs newer firmware** | only with *Allow older firmware* |
| **another build of the same version** | only with *Allow another build of the same version* |
| **never ran on real hardware** | only with *Allow board types never run on real hardware* |
| **did not report its version** | never: flash it over USB |

The three boxes are off whenever the window opens. They are decisions for this update, not
settings. The rules are ppuc-pinmame's own (`AllowFirmwareUpdate` and the others in ppuc.ini),
the same code.

`Update Selected` or `Update All` updates the boards one after the other:

- each board is asked again right before its transfer;
- a bar shows the progress;
- the board restarts with the new image and the window shows the version it came back with.

**Do not switch the machine off during an update.** A board interrupted while it writes its
flash needs a USB cable to recover.

## Bench

`Start Bench` configures the boards with the project, as a game would, and lets you drive them
by hand:

- **Switches** show open or closed as they change.
- **Coils**: `Pulse`, or a double-click.
- **Lamps**: on and off; `Colour...` and `Configured Colour` for LED lamps.
- **GI**: a string and its level (0 to 8).

**Safe by design.** The limits are ppuc-bus's, not only the window's:

- a coil is only pulsed, never held;
- the pulse is its maximum pulse time, at most 100 ms; 30 ms without one;
- one coil at a time, and half a second between two pulses of one coil;
- a flipper its board drives (`boardFlippers`) is pulsed like any coil, its button is only shown;
- `All Off`, `Stop Bench`, disconnecting and closing the window switch everything off.

The boards' own gate still decides: with the coin door open, high power stays off and coils do
not move.

## Compare

The boards found against the project's, one row per address:

- **present**: as configured;
- **missing**: configured, silent;
- **another type**: the board is not the type the project gives it;
- **not in the project**: answers, but the project has no such board;
- **virtual**: played by the host, silent as it should be.

Firmware older than what ppuc comes with, and firmware too old for what the rules use (GI
colours 0.5.9, switching a fast flip 0.5.10, lamp colours 0.5.11) or for LEDs that mix three
lamps (0.5.16, with mixed colors 0.5.11 on every board), are listed too.

What is wrong is also in **Issues** while the window is connected. A double-click opens the
board in the main window.

## At the cabinet

The simulator answers like the boards but takes an image and throws it away. What only a real
machine shows:

- that the adapter is listed and every board answers at 250000 baud;
- how long an update takes, and the new version afterwards;
- coils with high power on, and refused with the coin door open;
- LED colours and GI on the real strings.
