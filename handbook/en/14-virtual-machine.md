# Virtual Machine

`Run -> Virtual Machine...` runs the machine without a cabinet. Its boards run on io-boards' board
simulator with their real firmware, and ppuc-pinmame plays on them as it would in the machine.

You see what happens and can press switches, before anything is wired.

## What it needs

- **ppuc-pinmame**, as for `Run -> Play With ppuc-pinmame...` (Settings, under Run).
- **The board simulator**, `ppuc-io-sim`. It is found beside ppuc-pinmame, in its `sim/`
  folder or on the PATH. ppuc's `build.sh` builds it, io-boards' `sim/build.sh` too.
- **A libppuc with the simulator's transport**, in ppuc-pinmame (libppuc 538bfdf or later).
  Without it, the log shows the boards running and ppuc-pinmame never reaching the bus.

## Starting a run

1. Choose the **mode**:
   - **Bench test**: a switch, coil, lamp, flasher or LED string test of the machine.
   - **Lua game**: one of the project's custom games.
   - **Original ROM**: a variant that plays the ROM.
2. Choose the variant, and for a bench test which test.
3. `Start`. The variant is written to its run folder, the simulator starts its boards, and
   ppuc-pinmame configures them.

A ROM takes about 20 seconds to boot before its lamps move.

**The variant is the machine shown.** All three tabs follow the chosen variant:

- its own playfield picture, else the machine's
- its devices and their numbers
- its wiring

While a run is going the variant cannot be changed: stop the run first.

The coin door is closed by the tool once a board serves its switch, as in a cabinet: the boards'
high power needs it, a coil test too. Open it by choosing the switch and `Hold`.

`Stop` ends the run. Closing the window ends it too.

## Three views of one run

The tabs show the same run. What you choose in one is chosen in the others, and the panel on the
right says what it is, where it is wired and what it is doing.

- **Playfield**: the playfield picture with every placed switch, coil, lamp and LED.
  - A closed switch is blue, a coil that fires orange, a lit lamp amber, an LED in its colour.
  - Click a switch to press it, about as long as a ball rolls over it.
  - Shift-click or the context menu holds it closed, until you click it again.
- **Wiring**: the wiring diagram, with what is live drawn over it, wire by wire.
  - Click to choose. Alt-click a switch to press it, Alt-Shift-click to hold it.
- **Timeline**: what happened, in the simulator's order.
  - A lane for the switches and one per board; a square is a switch, a dot an output.
  - A line joins a cause to its effect. **Solid**: the board did it by itself, such as a
    slingshot fired by its fast switch, or a pulse that ended. **Dashed**: probably through the
    game, an output that went on shortly after a switch.
  - The table below lists every event with its `seq`, time, board and pin, number and cause.
    Choose one, and the panel lists what followed from it, with the milliseconds.
  - `Pause` keeps the timeline still to read it; the machine runs on.

## Found in the run

What the run finds is listed on the right and in the Issues list, as warnings, while the window
is open:

- a switch pressed that no board serves,
- an output that stays on at full power for more than a second (nothing bounds it, or the game
  held it),
- a setting a board refused, an error a board raised, a board's firmware crashing,
- bytes lost on the bus,
- a coil whose fast switch is an input of another board: it can never fire.

## Not what the machine does

The simulator runs the boards' code, not their electronics. Coil current, voltage drop and noise
on the bus are not there. A slingshot in attract mode does not fire, as in the machine: the game
switches the boards' fast switches on with a game.
