# Game Settings

A project is one machine that can run several games: the original ROM and custom games written in
Lua, each a **variant**. The machine is the same for all of them: boards, switches, outputs, LEDs,
their numbers and wiring. What differs is each variant's.

The machine's settings are under `Machine` at the top of the tree, a page each, and `Machine`
itself has the main ones: title, platform, the coin door switch, the game-on solenoid, whether the
boards drive the flippers, and the serial port.

## Variants

`Variants` in the tree lists the project's games. A variant's own entry has its title, its engine
(`pinmame`, the original ROM, or `script`, a custom game), its ROM and whether the game kit is
loaded; below it are its pages and its DIP switches. The pages depend on what the variant is:

- An **original ROM** has `Packs and Rules` (its part of `ppuc.ini`: the packs, AltSound, PUP,
  colorization, the rules), `Media` and its start menu card. The ROM runs tilt and ball save
  itself, so `Tilt`, `Ball Save`, `Switch Groups` and `Coil-GI Mappings` (which follow the ROM's
  coil numbers) are an expert's: they are there with `Show all settings`, or when they have
  something set.
- A **custom game** has `Game Without ROM` first, its game flow, then `Packs and Rules`, `Media`,
  the start menu card, `Tilt` and `Ball Save`; `Switch Groups` only with `Show all settings` or
  when it has groups.

The **start menu card** is `ppuc.ini`'s `[Menu]`:
the title, text and pictures `ppuc-menu` shows for the game, and its place among the others.

An imported game, an older project and a new game are one variant. `Add Variant` in the menu of
`Variants` (or of the project's top entry) adds another, a custom game. A rule or an output's or
LED string's effect can be limited to some variants with `Variants`; left empty, it is in all of
them.

`File -> Add Variant From...` adds another game of the same machine to the project: a config-tool
download, a zipped game folder or a project file, say the custom game for a machine whose project
holds the original ROM. Its variant comes along with its DIP switches, its rules and the files the
project does not have yet (its ROM, its packs); the switches and coils its settings name become the
project's with the same numbers. The project's machine stays as it is: where the import's wiring
differs (a device only one of them has, a debounce, a power), it is listed afterwards, for you to
check. It is one step, which `Edit -> Undo` takes back.

Saving writes the game folder of the first enabled variant into the project file, as before; the
checks look at every enabled variant. `File -> Export...` exports one variant, all of them for the
start menu, or a custom game for Visual Pinball X ([Project Files](01-project-files.md)).

## Tilt, Ball Save, Game Without ROM

These pages are the blocks of `game.yaml`, as ppuc reads them:

- `Tilt`: the tilt and slam tilt switches, the warnings, and the lamp flashed on a warning. Works
  under both engines.
- `Ball Save`: when and how often a drained ball is given back, the drain switches and the coil
  that kicks it out again. Works under both engines.
- `Game Without ROM`: the `emGame` block, for a game ppuc runs itself (engine `script`): balls,
  players, credits, the trough and shooter lane, what tilting does, replays and match.

Switches and coils are chosen from lists, by number and name, and follow when they are renumbered.
Lamps are numbers: one lamp number can light several LEDs. A field that is not set is not written,
and ppuc uses its own default for it; a number field shows `(not set)` then.

`Game Without ROM` also has the **Names** the rules call devices by, so that a rule survives a
rewire: `ppuc.game.coil("knocker")`, `ppuc.game.switch("outhole")`, `ppuc.game.lamp("shootAgain")`.
`Add Name`, choose coil, switch or lamp, and give the name and the device's number. A coil's or a
switch's name follows it when it is renumbered and goes when it is deleted; a lamp's stays a
number.

## Switch Groups

Switches the Lua rules ask about together. `Add Group` adds a row: name it and list its switch
numbers, separated by commas. A group without switches is not written. `buttons` is ppuc's own
group of the cabinet buttons and is not listed. The switches follow when they are renumbered and
leave the group when they are deleted; a disabled switch is left out of the group in the game
folder, with an issue saying so.

## Coil-GI Mappings

For Williams System 11 games that drive GI strings from a coil: while the coil is on, ppuc sets the
GI string to the `On` brightness, otherwise to `Off` (0 to 8).

## ppuc.ini

The settings ppuc-pinmame reads from the game folder's `ppuc.ini` are on pages by task. The
machine's:

- `Displays`: which DMD the machine has, then that one's settings, the translite and the virtual
  DMD's screen. Choosing a DMD enables it and disables the others (their `Enabled`); `Not
  chosen` writes no `Enabled` at all, and ppuc's defaults apply.
- `Sound`: the levels, the music, the speech.
- `Attract Mode`: the slides on the backbox screen.
- `Operation`: the serial line, the boards' timing, ball search, the coin door, NVRAM, firmware
  updates, the service tools.

A game's are on its variant: `Packs and Rules` (the ROM's packs, colorization, the rules, the
NVRAM) and the `Start Menu Card`. With `Show all settings`, the whole `ppuc.ini` of the machine
and of each variant is a page of its own too, by section as in the file. A setting left empty
is not written, and ppuc uses its own default; the grey text is the value ppuc's reference file
gives as an example, which is often the default. Hover over a setting for what it does.

A page shows what a game needs and what changes how it plays; the settings in bold are the ones
a game needs (the ROM, the engine, its packs, the DMD). `Show all settings` adds the expert ones:
paths the game folder implies, timings, firmware updates, rendering details. The box says how
many are hidden, and the tool remembers the choice. A setting with a value is shown either way.

Diagnostics are not part of a project: the debug output, the bench tests, `NoSound`,
`SwitchMonitor` and the like are chosen for one run in the Play dialog (Playing from the tool).
One a project sets anyway, an imported game's for example, is listed under `For one run only`
to be cleared, and the checks warn about it: saved, it applies on every start of the machine.

A game imported from config-tool has every setting written, with config-tool's defaults, because
config-tool wrote them all. Settings in the file that ppuc's reference does not know are listed at
the end of `Operation` (the machine's) or `Packs and Rules` (a variant's), under `Not in ppuc's
reference`.
