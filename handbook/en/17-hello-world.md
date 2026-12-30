# Hello World With One Board

One board, one push button, one LED: press the button, and the LED goes on. This chapter goes the
whole way there, from an empty project to a rule in Lua.

- **Part 1 needs no hardware.** The board runs in the board simulator.
- **Part 2 is the same project on a real IO_16_8_1.**
- **No 48 V anywhere.** Everything here runs on 5 V. Coils come later.

## What you need

For part 1:

- this tool
- **ppuc**, with `ppuc-pinmame`, `ppuc-bus` and the board simulator `ppuc-io-sim`, which come
  together. Choose `ppuc-pinmame` in `Settings...` under `Run`; the others are found beside it.

For part 2 as well:

- an **IO_16_8_1** and a USB-C cable that carries data
- a **USB-RS485 adapter** that can do 250000 baud
- a **5 V power supply**, 1 A or more
- a **push button** that closes when pressed
- a short **WS2812 LED string**, eight LEDs for example
- some wire

## Part 1: on the desk

### The project

1. `File -> New Project`, `A game of my own in Lua`.
2. Right-click `Machine`, `Add Board`. It is an `IO_16_8_1` with number 1. Name it `My first
   board`.
3. Right-click the board, `Add Switch`. Name it `Button` and check `Cabinet button`. It has number
   1 and connector 1.
4. Right-click the board, `Add LED String`. Name it `LEDs`, and set `Number of LEDs` to what your
   string has, here 8. Its connector is 25.
5. Right-click the string, `Add LED`. Name it `Hello` and choose a green `Color`. It has number 1
   and is the first LED of the string.

### What a pinball machine cannot do without

ppuc plays a game without a ROM only if it has a start button, a trough for the balls and a coil
that kicks a ball out of it. Your board has no trough, so give it one that is **not connected**:

1. Right-click the board, `Add Switch`. Name it `Trough (not connected)`.
2. Right-click the board, `Add Output`. Name it `Trough kicker (not connected)`.
3. Under `Variants`, open `Custom Game` and its page `Game Without ROM`:
   - `Start switch`: the button
   - `Trough: switches`: the trough
   - `Trough: kick coil`: the trough kicker

No ball ever lies in this trough, so no game starts and the coil is never fired. Only your rule
plays.

### The rule

1. Below the custom game, right-click `Game Rules`, `Add Rule`.
2. Open `Details` and set the `Title` to `Hello World`.
3. Put this in as its Lua:

```lua
-- Hello World: the button switches the LED on and off.
local BUTTON = 1
local LED = 1

local on = false

function ppuc.onSwitchChanged(number, state)
  if number == BUTTON and state == 1 then
    on = not on
    ppuc.setLamp(LED, on)
    print(on and "Hello World!" or "Good bye!")
  end
end
```

What it says:

- `ppuc.onSwitchChanged` is called whenever a switch changes; `state` is 1 when it closes.
- `BUTTON` and `LED` are the **numbers** of the two in the project, not their connectors.
- `ppuc.setLamp` switches the LED. Its color comes from the project.
- `print` writes to the log.

`Issues` has to be empty now. Save the project.

### Playing it

1. `Run -> Virtual Machine...`
2. Choose the mode `Lua game`, then `Start`. The board is ready after a few seconds.
3. Go to the tab `Wiring` and Alt-click the button (Option-click on macOS).

The first LED of the string turns green, and the log says `Hello World!`. The next click switches
it off again.

What runs there is the board's real firmware. If it works here, the project is right, and only the
wiring is left. More about this window: [Virtual Machine](14-virtual-machine.md).

## Part 2: on the real board

### 1. The firmware

A new board gets its firmware over USB, once. Later it is updated over the bus
([Boards](15-boards.md)).

1. Connect nothing to the board but the USB cable.
2. Hold `BOOT`, press `RESET` briefly, let go of `BOOT`. The board appears on the computer as a
   USB drive, `RPI-RP2`.
3. Copy the image for the board onto it: `IO_16_8_1-<version>.uf2`, from the folder `firmware`
   beside `ppuc-pinmame`. Take no other board type's.
4. The drive disappears and the board starts. Its LED is on, with a very short gap every second:
   it is alive and waits for the host.

Unplug the USB cable.

### 2. Address and jumpers

- **DIP switch ADDRESS:** switch 1 ON, 2 to 4 OFF. That is number 1, as in the project.
- **JP2** closed: this board is the end of the bus.
- **JP1 and JP3** closed only if your adapter has no bias resistors. Its data sheet says so.

### 3. The wiring

**With the power off.** The names are the ones printed on the board.

| From | To |
|---|---|
| Power supply + 5 V | `5_IN` |
| Power supply ground | `G` beside it |
| LED string 5 V | another `5_IN` |
| LED string data in (`DIN`) | `25` |
| LED string ground | `G` beside `25` |
| Button, one side | `1` |
| Button, other side | the outermost `G`, at the end of the row 13 to 16 |
| Adapter `A` | `A` beside `SHD` |
| Adapter `B` | `B` beside `SHD` |
| Adapter ground, if it has one | the outermost `G` of the same connector |

- **5 V only.** Leave `HV_IN` and everything marked `HV` empty. 5.5 V is the limit at `5_IN`; more
  can destroy the board.
- **The LED string has a direction.** The data go in at `DIN`; arrows on the string point away
  from it.
- **USB does not feed the LED string**, only the board. The string needs the power supply.
- **A and B** are swapped on some adapters. Nothing breaks if they are the wrong way round; the
  board just does not answer.
- **Older boards** have some terminals of the bus connector and of the row 13 to 16 labelled
  wrongly. The ones named in the table are right on all of them.

### 4. Does it answer?

1. Switch the power supply on and plug the adapter into the computer.
2. `Run -> Boards...`, choose the adapter's port, `Connect`.
3. Board 1 is listed as an `IO_16_8_1`, with its firmware.

### 5. The bench

`Start Bench`, still without a rule:

- press the button: it changes to closed, and back
- switch the lamp `Hello` on: the first LED turns green

Both work? Then the wiring is right. `Stop Bench`, and close the window.

### 6. Hello World

1. `Run -> Play With ppuc-pinmame...`
2. `On the boards, through a USB-RS485 adapter`, with the adapter's port.
3. Play, and press the button.

The LED goes on, and the window says `Hello World!`.

## When it does not work

| What you see | What to check |
|---|---|
| No drive `RPI-RP2` | a USB cable that only charges; `BOOT` not held during `RESET` |
| The adapter's port is missing | its driver; on Linux the group `dialout` for your user |
| The board does not answer | power? A and B swapped? ADDRESS set **before** switching on? |
| The board answers now and then | the jumpers: JP2, and for an adapter without bias JP1, JP3 |
| The button does nothing | connector 1 and ground; try it on the bench first |
| The LED stays dark | 5 V at the string, `DIN` and not `DOUT`, a common ground |
| Red instead of green | another `LED type` of the string: `RGB` instead of `GRB` |
| Works on the bench, not in the game | the rule: its numbers; the log names an error in it |

## What next

- **Change the rule.** `ppuc.blinkLamp(LED, 250, 250)` makes the LED blink,
  `ppuc.setLampColor(LED, "FF0000")` makes it red ([Rules](08-rules.md)).
- **Give the string an effect**, a comet or a rainbow ([Effects](09-effects.md)).
- **A second board:** its own address, the bus from the first board to the second, and JP2 closed
  on the last one only ([Wiring](05-wiring.md)).
- **The first coil** needs 48 V, and that is a different matter:
  - Read [Wiring](05-wiring.md) first: two wires of its own for every coil, never bridged.
  - Set its `Maximum pulse (ms)` before you connect it. It keeps the coil from burning.
  - Try it on the bench, which only ever pulses a coil briefly.
  - Switch the 48 V off before you touch the wiring. The large capacitor on the board stays
    charged for a while: measure before you reach in.

The finished project is in this tool's repository, `examples/hello-world`:
`File -> Import Game Folder...` opens it.
