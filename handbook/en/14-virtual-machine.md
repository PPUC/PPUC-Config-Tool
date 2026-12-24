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
- **For the bench, ppuc-bus**, which comes with ppuc beside ppuc-pinmame. The bench needs no
  ppuc-pinmame.

## Starting a run

1. Choose the **mode**:
   - **Bench test**: the machine's boards on ppuc-bus, as in `Run -> Boards...` at the
     cabinet ([Boards](15-boards.md)). **By hand**, the **coil test** (every coil in turn, once
     a second) or the **lamp test** (every lamp in turn).
   - **Lua game**: one of the project's custom games.
   - **Original ROM**: a variant that plays the ROM.
2. Choose the variant, and for a bench test which test.
3. `Start`. The variant is written to its run folder, the simulator starts its boards, and
   ppuc-pinmame, or ppuc-bus for the bench, configures them.

**In the bench** a click drives the outputs too:

- a click on a **coil** pulses it, for its maximum pulse time, at most 100 ms;
- a click on a **lamp** switches it on or off, one that mixes three lamps with all three;
- switches are pressed as in every mode.

The same limits as at the cabinet hold, because the same program sets them: one coil at a time,
half a second between two pulses of one coil. Stop switches every output off.

**Configuring takes a while.** Before a bench test steps, ppuc-bus sends the boards every
setting, one at a time, each acknowledged: for a whole machine over a thousand, about 13
seconds. The status line counts the acknowledged settings. Stopping before the end leaves the
boards half configured, and ppuc-bus then reports boards that did not acknowledge; the log says
that this came from the stop. When the configuration fails by itself, it is a finding.

**Pause** stops the coil or lamp test stepping; the status line says so, with the lamp it holds. The run and its recording go on; `Go On` steps
again.

**Stop keeps the recording.** After a run, scroll through it in the timeline and take the views
back to any moment of it. The next `Start` begins a new one.

For ppuc-pinmame's own switch, flasher and LED string tests, use `Run -> Play With
ppuc-pinmame...`.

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
  - **Live as on the playfield**: a closed switch blue, a coil that is on orange, its pin and
    wires with it.
  - **LEDs in their own colour**: each box of an LED string's chain is lit in the colour and
    brightness the board drives. The string's data line on its board lights while any of its
    LEDs is on.
  - **What changed flashes**: a ring around it for a moment, so a short coil pulse in the coil
    test or the next lamp of the lamp test is seen.
  - Click to choose. Alt-click a switch to press it, Alt-Shift-click to hold it.
- **Timeline**: every signal of the run over time, as a logic analyser shows it.

## The timeline

**One track per signal.** Every switch, coil, motor, lamp, flasher, GI and LED of the variant
has a track, grouped under its board. A signal the project does not know gets a track once it
does something.

- A switch is high while it is closed.
- Off is a thin baseline. On is a raised bar.
- An output is as high as its power: full for a coil's pulse, lower while it holds.
- An LED is drawn in its colour; brighter is higher.
- The first track, **Boards and bus**, marks boards starting and stopping, ppuc-pinmame coming
  to the bus, and findings.
- Click a board's name to fold its tracks away. Folded, it still marks where any of them
  changed.
- **Folds stay.** A new run, another variant and the next window on the project keep the
  groups folded and the kinds hidden as you left them.
- `Switches`, `Lamps` and `Coils` show or hide every track of that kind, in every board, for as
  long as the window is open. `Lamps` are lamps, flashers, GI and LEDs; `Coils` are coils,
  motors and the other outputs.

**The bus.** The group `Bus` has a lane for each sender on the wire: the host, then every
board.

- Each frame is a bar over its time on the wire, as a logic analyser's RS485 decoder draws it.
- **Colours**: output frames orange, switch answers blue, "no change" grey, configuration
  purple, administration teal.
- **Red**: a collision (two senders at once) or a frame whose CRC is wrong.
- Zoomed in, a bar says its type and what it carries.
- A click on a frame shows it in the panel: sender, time, length, CRC, its header (switch
  token, sequence, epoch, flags), what it says, and its bytes.
- **In words, with the project's names**:
  - a setting: `Board 3 · PWM output GPIO 24 (Ball Release (output 1)): max pulse time =
    150 ms`, and its acknowledgement `→ accepted`;
  - an output frame: the coils and lamps on by name, the GI levels, and what changed since the
    host's frame before;
  - a switch frame: the switches closed by name, and what changed;
  - a mapping frame: which device a bit is.
- `Bus` hides the lanes; the simulator then stops telling the frames.

**Back in time.** A click on the ruler takes the playfield and the wiring to that moment.

- They show the lamps, LED colours, outputs and switches as they were then, from the recorded
  changes.
- The toolbar says `At … s` instead of `Live`.
- `Back to Live`, or `Esc` in the timeline, shows the machine now again.
- It works while the run goes on, and after `Stop`.

**A window of time.** Drag on the ruler to choose one. `Bus in a Window` below the tracks sums
up its bus on the left, its edges and a headline on top, then a table of figures (what went
wrong in red) and a table of frames by sender and type:

- frames and bytes, and how busy the wire was;
- the host's cycle (from one output frame to the next) and the switch chain (from the end of
  the output frame to the last board's answer), least, mean and most;
- collisions, damaged frames and noise;
- the longest pause, and the pauses over 10 ms;
- the frames the view missed, in red: the computer was too busy to take every frame. The
  simulator does not wait for the view, so the bus ran on as before; pauses and cycles in that
  stretch are the view's holes, not the bus's;
- frames and bytes by sender and type.

**The host's cycle** depends on `OutputFrameFixedRate` in the variant's runtime settings:

- **Off** (the default): the host waits the whole `OutputFrameIntervalMs` after each switch
  chain. A cycle is the interval plus the output frame plus the chain: with five boards and
  4 ms, about 7.5 ms, 130 frames a second. The pause before each output frame is the interval.
- **On**: a frame every `OutputFrameIntervalMs`, the chain inside it. With five boards, a
  4 ms cycle, 250 frames a second. The pause after the chain is what is left of the interval,
  never less than `OutputFrameMinGapUs`.

The machine's own bus shows the same with a logic analyser (ppuc `docs/BUS_MEASUREMENT.md`);
measure it there before keeping `OutputFrameFixedRate` on.

**Change the window** with the mouse:

- Drag either edge to move it, by its handle on the ruler or anywhere along it; near an edge
  the pointer turns into a resize arrow.
- Drag the band on the ruler to move the whole window.
- With Shift, an edge snaps to the nearest frame's start.
- `From` and `to` take the times as numbers.
- A click in the band still takes the views to that time; a drag on the ruler outside it
  chooses a new window.

The frames of the window are listed beside it, in words; the tooltip has the whole of it. A
click on one chooses it, and the panel on the right decodes it, what it says first. `Export CSV...` and
`Export JSON...` write them all. `Visible Part` takes what the timeline shows.

**The whole run is kept.** Zoom and scroll through it:

- The wheel zooms around the mouse, from a microsecond to the whole run. On a trackpad, pinch.
- Drag, Shift-wheel or the scroll bar scrolls. `+` and `-` zoom, `Home` shows the whole run.
- `Follow the run` keeps the present at the right edge. Scrolling back stops it; scrolling to
  the end, or `End`, starts it again.
- The mouse shows the time under it. Its tooltip gives the value of the track there.

**Causes.** A line joins a cause to its effect.

- **Solid**: the board did it by itself, such as a slingshot fired by its fast switch, or a
  pulse that ended.
- **Dashed**: probably through the game, an output that went on shortly after a switch.

**The table** (`Events`) below lists every event with its `seq`, time, board and pin, number and cause.
Choose one, and the panel lists what followed from it, with the milliseconds. A click on a
track chooses its component; a click on one of its edges chooses that event.

The bench by hand drives only what you click; the coil and lamp tests, a Lua game and the ROM
drive the outputs by themselves.

## The log of a run

Every run writes a log, a folder of its own:

- `ppuc-pinmame.log`: what ppuc-pinmame wrote; in the bench `ppuc-bus.log`, what ppuc-bus
  wrote.
- `ppuc-io-sim.log`: what the board simulator wrote.
- `events.jsonl`: every line of the simulator's state API, one JSON object a line, every
  frame on the bus included.

`Log Folder` opens the last run's. The folders are under the tool's application data, in
`logs/virtual-machine/`, named by when the run started and what ran. The newest 20 are kept.

## Found in the run

What the run finds is listed on the right and in the Issues list, as warnings, while the window
is open:

- a switch pressed that no board serves,
- an output that stays on at full power for more than a second (nothing bounds it, or the game
  held it),
- a setting a board refused, named (`PWM output 3, max pulse time 0`), an error a board
  raised, a board's firmware crashing,
- bytes lost on the bus,
- damaged frames and collisions: the host sent while a board was still answering. Every board
  hears the same damaged frame, so all of them report it at once. In the simulator a busy
  computer can delay a board's answer; run again with less going on before looking for a
  fault,
- a coil whose fast switch is an input of another board: it can never fire.

## Not what the machine does

The simulator runs the boards' code, not their electronics. Coil current, voltage drop and noise
on the bus are not there. A slingshot in attract mode does not fire, as in the machine: the game
switches the boards' fast switches on with a game.
