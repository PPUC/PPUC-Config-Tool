# Editing

`Help -> Handbook` (F1) opens this handbook beside the window, at the chapter about what is
shown: a rule's, a table's, the playfield's. Search it at the top.

The window shows the game on the left: its boards, with every switch, output, LED string and
matrix on them, the DIP switches and the rules. LEDs and effects are under their string or output,
matrix switches and lamps under their matrix. Choose one, and its fields are on the right.

## Fields

Numbers are changed in their boxes, flags by checking them, choices from their lists. Where a
field names another part of the game, the list offers them by number and name:

- `Board`: the board a device is on. Changing it moves the device in the tree, and `Connector`
  then offers that board's connectors.
- `Connector`: the board's connectors a device of this kind can use, by the labels printed on the
  board (`In_3 (GPIO 5)`). A switch gets the inputs, an output the outputs (on an IO_16_8_1 the
  inputs as well, for low power), an LED string the LED connector, a lamp on an Out_8x10 the lamp
  drivers. A connector a device cannot use is shown as "not usable here".
- `Fast-flip switch` and `Stop switches`: the switch that fires an output on the board itself,
  and the switches that cut it.

Renumbering a switch changes nothing else: everything that names it, the outputs' fast-flip and
stop switches and the switches `game.yaml` names, follows by itself.

`Enabled`, unchecked, keeps a part in the project and leaves it out of the game folder, with
everything that belongs to it.

Fields the tool has no box for are listed under `Other fields`, as they are in the file. They are
kept, and plain values can be changed there.

A rule's Lua is edited below its fields, with colors, completion and checks; see
[Rules](04-rules.md).

## Language

The tool speaks the language of the operating system when it has it (English, German), else
English. `Language` in the menu bar chooses another; it changes at the next start. This handbook,
the checks' messages and the names of `ppuc.ini` settings are English.

## Runs of LEDs and the order of rules and slides

Right-click an LED string for `Add GI Run...`: a run of LEDs in one go, every position from the
first to the last, each named after its position ("GI 12"), with one GI string number, color and
role. A run over a position another LED already has is refused; the string grows when the run
goes beyond its end.

Right-click `Rules` or `Slides` for `Order...`: drag them into the order they are loaded or
shown in.

## Adding and deleting

Right-click in the tree: a board offers to add a switch, an output, an LED string or a matrix; an
LED string an LED or an effect; the game a board, a DIP switch or a rule. A new part gets the next
free number and the first free connector of its kind, and a new coil a maximum pulse time, so it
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
the end of its string. Errors are what the machine refuses or what can damage it; warnings work,
but probably not as meant. A part with an error is red in the tree, and the field to look at is
marked in its form. Double-click an issue to go there.

Exporting a game with errors asks first.
