# Editing

`Help -> Handbook` (F1) opens this handbook beside the window, at the chapter about what is
shown: a rule's, a table's, the playfield's. Search it at the top.

The window shows each open project on the left. Its own entry, the project's name at the top, is
its overview ([Getting Started](01-getting-started.md)). Below it, a project has three parts:

- `Machine`: what every game of the machine shares. Its own entry has the title, platform, coin
  door and serial port. Below it come first `Boards`, with every switch, output, LED string and
  matrix on them (the entry itself shows the boards as a table); then its settings by task
  (displays, operation), the playfield, the wiring (`wiring.md`), the shared files and the
  manual and sources; then the attract slides, and `Summaries`: every part of a kind in one
  table. LEDs and effects are under their string or output, matrix switches and lamps
  under their matrix.
- `Variants`: the games the machine runs, the original ROM and custom games, each with its pages,
  its DIP switches and its rules ([Games](07-games.md), [Rules](08-rules.md)),
  and `Summaries` of all rules and DIP switches.

Choose an entry, and its fields are on the right.

## Groups in the tree

A board's devices and a string's LEDs are grouped under headings, folded until you open them, so
a board with forty switches or a string of 200 LEDs does not fill the tree:

- **On a board**: `Switches`, `Switch Matrices`, `Outputs` (coils, flashers, lamps and motors
  alike), `LED Strings` and `Lamp Matrices`. A heading is there only when the board has some.
- **On an LED string**: `Effects` first, then `LEDs`, by their position on the string.
- **A heading's tooltip** says how many it holds. What you open stays open while you edit, and
  a part you choose (in a table, from an issue) opens its heading.
- **Without the kind in front**: under `Switches` a switch is `15 Shooter Lane`, not
  `Switch 15 Shooter Lane`; the heading already says what it is. The same under `Outputs`,
  `LEDs` and `Effects`.
- **The number in front** is bold, to find a part by it among the names.
- **Sorted** as you choose with the two buttons in the bar at the top, under `View > Sort
  Parts`, or from a heading's right-click menu:
  - `By Number`: by the part's number, the start.
  - `By Name`: alphabetically, by its name.
- **An LED's color** is a round dot, a table's color a square.

## Fields

Numbers are changed in their boxes, flags by checking them, choices from their lists. Hold the
mouse over a field or its name for what it means.

A form shows what a part needs and what changes how it works. The names in bold are what it
needs: a device's board, connector and number, an output's power and maximum pulse, a board's
type. Expert fields (debouncing, a board's polling, a coil's ROM speed, an effect's priority, the
timings of game.yaml's blocks, ...) are left out until you check `Show all settings`, which says
how many a form hides; the tool remembers the choice for every form. A field with a value is
shown either way. Where a field names another part of the game,
the list offers them by number and name:

- `Board`: the board a device is on. Changing it moves the device in the tree, and `Connector`
  then offers that board's connectors.
- `Connector`: the board's connectors a device of this kind can use, by their numbers as
  config-tool counts them (1 to 25: on an IO_16_8_1 the inputs 1 to 16, the outputs 17 to 24,
  the LED connector 25). A switch gets the inputs, an output the outputs (on an IO_16_8_1 the
  inputs as well, for low power), an LED string the LED connector, a lamp on an Out_8x10 the lamp
  drivers. A connector a device cannot use is shown as "not usable here".
- `Fast-flip switch` and `Stop switches`: the switch that fires an output on the board itself,
  and the switches that cut it.

A flipper is set up by its windings:

- **Two outputs, power and hold winding** (Williams, Bally): the power winding has the
  end-of-stroke switch as its stop switch and a maximum pulse of 1 to 40 ms. The hold winding has
  neither.
- **One winding with hold power** (Stern SAM): a `Hold power` and the time it starts after, a
  maximum pulse of 0 and no stop switch. A stop switch or a short pulse would drop the flipper
  with the button still held.

Levels are percentages: an output's `Power` and `Hold power`, an effect's minimum and maximum
intensity and an LED string's `Brightness` are entered as 0 to 100 % and written to the game
folder as ppuc reads them, 0 to 255 (50 % is 128). A level that is not changed keeps its value.

An output's `Maximum pulse` bounds how long one pulse lasts, its `Cool-down` how soon the next one
may come: the board keeps a coil or motor off that long after every activation, whatever the game
asks meanwhile, and a request in that time waits for its end. Give it to a coil the game fires
again and again, never to a flipper winding. For a sling or a jet it is how soon its switch may
fire it again, as a kick rattles the leaf shut: giving a coil a `Fast-flip switch` that makes it
one proposes 100 ms, which the board also falls back to without a value; a lower value such as 80
ms is taken. It needs io-boards firmware 0.5.12; older firmware ignores it.

Renumbering a switch changes nothing else: everything that names it, the outputs' fast-flip and
stop switches and the switches `game.yaml` names, follows by itself.

`Enabled`, unchecked, keeps a part in the project and leaves it out of the game folder, with
everything that belongs to it.

Fields the tool has no box for are listed under `Other fields`, as they are in the file. They are
kept, and plain values can be changed there.

A rule's Lua is edited below its fields, with colors, completion and checks; see
[Rules](08-rules.md).

## A board's type

Below a board's `Type` the form shows a photo of such a board: IO_16_8_1, IO_16x8_matrix,
Opto_16 or Out_8x10. It tells the boards apart and shows where the ADDRESS switch and the
connectors are. Click it to see it large and zoom in. A virtual board shows none.

## A board's address

Every board on the bus answers to its own address, its `Number`. On the board it is set with the
4-way DIP switch marked ADDRESS (switches 1 to 4, ON at the top). Beside `Number` the form draws
that switch as it must be set, and says it in words; it follows the number as you change it.

- **Binary:** switch 1 is the lowest bit, ON is a 1. 1 is switch 1 ON, 2 is switch 2, 5 is
  switches 1 and 3.
- **0 to 7:** every board type reads switches 1 to 3 only. Switch 4 is not read (it once turned
  on USB debugging); leave it OFF. The bus takes eight boards as well.
- **Set it before power-on:** the board reads its address when it starts.
- **Virtual boards** (`Host-owned (not built)`) have no switch to set.

| Number | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- |
| 0 | OFF | OFF | OFF | OFF |
| 1 | ON | OFF | OFF | OFF |
| 2 | OFF | ON | OFF | OFF |
| 3 | ON | ON | OFF | OFF |
| 4 | OFF | OFF | ON | OFF |
| 5 | ON | OFF | ON | OFF |
| 6 | OFF | ON | ON | OFF |
| 7 | ON | ON | ON | OFF |

A number from 8 up cannot be set: with switch 4 ON the board still answers as the number minus
8. The form says so in red, and `Issues` lists it as an error. config-tool's documentation lists
0 to 15, from the time switch 4 still did something. The wiring document
([Wiring](05-wiring.md)) has the switch for each board, to set it from paper.

## Back and forward

The arrows at the top of the window, as in a web browser, go back to what was shown before and
forward again: a part, a page of the machine or of a game, or a table. `View -> Back` and
`View -> Forward` do the same (Cmd+[ and Cmd+] on macOS, Alt+Left and Alt+Right elsewhere). A part
deleted in between is skipped.

## Settings

`File -> Settings...` (on macOS `PPUC Config Tool -> Settings...`, Cmd+,) holds the tool's own
settings, not the game's (and, under `Run`, where ppuc-pinmame and Visual Pinball X are and the
games folder on the USB stick; see [Project Files](02-project-files.md)):

- **Theme**: light, dark, or as the operating system has it. It changes at once.
- **Language**: the tool speaks the language of the operating system when it has it (English,
  German), else English; here you choose another. It changes at the next start. This handbook is
  in English and German; the checks' messages and the descriptions of `ppuc.ini` settings are
  English.

## Copy and paste

`Edit -> Copy` (Ctrl/Cmd+C) copies the part chosen in the tree, or the rows selected in a table,
with everything that belongs to it, as deleting it would take it along: a board with its
switches, outputs (and their effects), LED strings (and their LEDs and effects) and matrices.
`Edit -> Paste` (Ctrl/Cmd+V) pastes it into this game or into another one open in a second
window:

- A part that belongs to something goes onto what is chosen: switches onto the chosen board (or
  the board of the chosen switch), LEDs onto the chosen LED string. With nothing fitting chosen,
  it goes back onto what it belonged to, when this game has it.
- Numbers, connectors and LED positions that are taken become the next free ones; a pasted board
  gets a board number of its own.
- References among the copied parts follow them (an output's fast-flip switch copied with it).
  One to a part this game does not have is left out, and the tool says so.

`Edit -> Duplicate` (Ctrl/Cmd+D) is copy and paste in one, where the original is. Each is one
step for `Edit -> Undo`. In a text field, the keys copy and paste text as usual.

## LED positions count from 1

An LED's place on its string is counted from 1 everywhere in the tool: the form's `Position in
the string`, the LED table, `Segments`, `Add GI Run...`, the messages and `wiring.md`. The first
LED after the board is 1. io-boards.yaml counts from 0, as the board does: the tool writes the
position one lower, as it writes a port's GPIO for the connector label it shows, and reads it
back one higher.

## Runs of LEDs and the order of rules and slides

Right-click an LED string for `Add GI Run...`: a run of LEDs in one go, every position from the
first to the last, each named after its position ("GI 12", counted from 1), with one GI string number, color and
role. A run over a position another LED already has is refused; the string grows when the run
goes beyond its end.

Right-click a variant's `Effects` or `Game Rules`, or `Slides`, for `Order...`: drag them into the order they are loaded or
shown in.

## Adding and deleting

Right-click in the tree: a board offers to add a switch, an output, an LED string or a matrix; an
LED string an LED or an effect; the game a board, a DIP switch or a rule. A board's heading adds
what it lists to the board: `Switches` a switch, `Outputs` an output. A new part gets the next free
number and the first free connector of its kind, and a new coil a maximum pulse time, so it
starts out valid.

`Delete` (or the Delete key in the tree) removes a part with everything that belongs to it, after
asking: a board with what is on it, a string with its LEDs. Lists that named a removed switch lose
it.

## Undo

`Edit -> Undo` and `Redo` take back every change, also adding and deleting. Typing into one field
is one step. Saving does not end the history; undoing past a save marks the game as changed again.

## Issues

The `Issues` panel lists what is wrong with the game, as soon as it is: a switch on an output, two
parts on one connector, two switches with one number, a coil nothing stops, a flipper power winding
without a maximum pulse time of 1 to 40 ms, a matrix with rows its board cannot scan, an LED beyond
the end of its string. Missing safety settings are warnings: a sling or a jet without a cool-down
or a kick length, a motor without a maximum pulse time, a flasher bulb on an output without one
(the board cuts it after 1000 ms). Errors are what the machine refuses or what can damage it; warnings work,
but probably not as meant. A part with an error is red in the tree, and the field to look at is
marked in its form; an issue of the machine or of a variant is shown on the page that has its
field. Each issue is a link: a click goes where it is fixed, the part or the page
that has the field (a variant's page, the machine's `Operation` for a `ppuc.ini` setting, ...),
and puts the cursor in the field. Where that field or page is an expert's, `Show all settings`
is switched on.

Exporting a game with errors asks first.
