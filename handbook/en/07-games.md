# Games

A project is one machine that can run several games: the original ROM and custom games written in
Lua, each a **variant**. The machine is the same for all of them: boards, switches, outputs, LEDs,
their numbers and wiring. What differs is each variant's.

## Variants

`Variants` in the tree lists the project's games. A variant's own entry has its title, its engine
(`pinmame`, the original ROM, or `script`, a custom game), its ROM and whether the game kit is
loaded; below it are its pages and its DIP switches. The pages depend on what the variant is:

- An **original ROM** has `Packs and Rules` (its part of `ppuc.ini`: the packs, AltSound, PUP,
  colorization, the rules), `Displays`, `Sound`, `Attract Mode`, `Media` and its start menu card. The ROM runs tilt and ball save
  itself, so `Tilt`, `Ball Save`, `Switch Groups` and `Coil-GI Mappings` (which follow the ROM's
  coil numbers) are an expert's: they are there with `Show all settings`, or when they have
  something set.
- A **custom game** has `Game Without ROM` first, its game flow, then `Packs and Rules`, `Displays`,
  `Scoreboard`, `Sound`, `Attract Mode`, `Media`,
  the start menu card, `Tilt` and `Ball Save`; `Switch Groups` only with `Show all settings` or
  when it has groups.

The **start menu card** is `ppuc.ini`'s `[Menu]`: the title, text and pictures `ppuc-menu`
shows for the game, and its place among the others.

How a game sounds and how it waits for players are the game's, not the machine's:

- **`Sound`**: the levels (`[Audio]`), the pause between songs, the speech (`[Speech]`). The
  sound card's rate stays the machine's, on its `Operation`.
- **`Attract Mode`**: `[Attract]`, when the slides start, how long each stays, the buttons that
  step through them.
- **`Media`**: the translites, the music and the packs ([Media](10-media.md)).

A project from before these were a game's opens with the machine's values copied into every
variant; a variant that had set one of its own keeps it.

An imported game, an older project and a new game are one variant. `Add Variant` in the menu of
`Variants` (or of the project's top entry) adds another, a custom game. A rule, a slide or an
output's or LED string's effect can be limited to some variants with `Variants`; left empty, it is
in all of them.

Numbers are the machine's: every variant drives an LED by its `Number`, the ROM's lamp. Where the
ROM drives two devices by one lamp (Dirty Harry's two upper jets by lamp 84), a custom game can
light them apart: give one of them a `Variant number`, a lamp the ROM never drives (above 88 on
WPC), and check the custom game in `Variant number in`. That variant's `io-boards.yaml` has the LED
at its variant number, its rules switch it with `ppuc.setLamp`; every other variant keeps the
`Number`. Both fields are in the LED's expert fields; one of them without the other is a warning.

`File -> Add Variant From...` adds another game of the same machine to the project: a config-tool
download, a zipped game folder or a project file, say the custom game for a machine whose project
holds the original ROM. Its variant comes along with its DIP switches, its rules and the files the
project does not have yet (its ROM, its packs); the switches and coils its settings name become the
project's with the same numbers. The project's machine stays as it is: where the import's wiring
differs (a device only one of them has, a debounce, a power), it is listed afterwards, for you to
check. It is one step, which `Edit -> Undo` takes back.

Saving writes the game folder of the first enabled variant into the project file, as before; the
checks look at every enabled variant. `File -> Export...` exports one variant, all of them for the
start menu, or a custom game for Visual Pinball X ([Project Files](02-project-files.md)).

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

### Kit Add-ons

A custom game's own page has the box `Kit add-ons`. An add-on is Lua on PPUC's game kit that a game
carries in its folder (`addons/<name>/`, with its `addon.yaml`: name, version, author, license, the
kit it needs), written by PPUC (the video mode games, `video`, from ppuc's `lua/addons/`) or by
others; ppuc ships the kit without them. `Add From Folder...` or `Add From Zip...` brings one into
the project, or replaces the project's of the same name with this version after asking; it refuses
one that needs a newer kit than the one beside the `ppuc-pinmame` of Settings -> Run. The project
keeps each add-on once, among its own files (`project/media/addons/<name>/`); a variant uses the
ones checked, and every save and export copies them into its game folder and table package.
`Remove` takes one out of the project once no variant uses it. A variant that names an add-on the
project does not have is reported in Issues.

## Switch Groups

Switches the Lua rules ask about together. `Add Group` adds a row: name it and list its switch
numbers, separated by commas. A group without switches is not written. `buttons` is ppuc's own
group of the cabinet buttons and is not listed. The switches follow when they are renumbered and
leave the group when they are deleted; a disabled switch is left out of the group in the game
folder, with an issue saying so.

## Coil-GI Mappings

For Williams System 11 games that drive GI strings from a coil: while the coil is on, ppuc sets the
GI string to the `On` brightness, otherwise to `Off` (0 to 8).

## Packs and Rules

A variant's part of `ppuc.ini`: whether its packs, its colorization and its rules are used, and
their settings. The switches follow from what the variant holds: an AltSound pack turns
`AltSound` on, a PUP pack `PUP`, a colorization (`pinmame/altcolor/`) `AltColor`, a backglass
(`.directb2s`) `B2S`, an enabled rule `Rules`. The first entry of each list says what the tool
writes when it is left unset (`automatic: true, the variant has an AltSound pack`, or
`automatic: not written, no AltSound pack`); choose `true` or `false` only to override it. What
the project sets wins, `false` included.

`Scorbit` follows from nothing: switched on, ppuc loads Scorbit's plugin, which hands the ROM,
the game's memory and the DMD to the Scorbit VPX Helper (Scorbit Desktop) on the same computer
for score tracking. It needs a variant with a ROM and the Helper; ppuc sends nothing itself.

## Displays

What a game uses of the machine's displays. The machine says what is attached ([Machine](04-machine.md));
each game says which of it it uses and how:

- `The machine's DMDs this game uses`: each DMD attached to the machine, used unless unchecked
  (the game's own `[<DMD>] Enabled = 0`, laid over the machine's).
- `The backbox screen`: `Show a virtual DMD on it` for a game whose DMD is drawn on the screen,
  as an original ROM on a machine with an LCD in the backbox; its place and look (screen,
  size, renderer) below. A custom game shows its scoreboard there instead: the page says
  whether the game has one (`scoreboard/scoreboard.yaml`, on its media page). What else the
  screen shows, the translite, a B2S backglass or PUP videos, follows from the game's files.

Dirty Harry on a machine with an LCD, for example: the original ROM shows a virtual DMD on the
screen, with its Serum colorization as a pack ([Media](10-media.md)); Trinity, the custom game,
shows no virtual DMD but its scoreboard.

## Scoreboard

A custom game's own full screen on the backbox (ppuc's HANDBOOK, "The scoreboard"): a frame, the
scores, the game's signs and the scene videos in a window. Its page shows it as ppuc draws it,
with ppuc's own `ppuc-scoreboard-preview` (found beside ppuc-pinmame, Settings -> Run, or on the
PATH), so what you see is what the backbox shows:

- `As ppuc Draws It`: the preview, to zoom and pan as a picture. Made up here, never saved:
  the players and whose turn it is, the ball, `Game over` (attract), `Free play`, a language of
  the layout's translations, and a callout at one of its spots. `Full Screen` shows it over a
  whole screen, drawn at that screen's size; with several screens its menu chooses one (the
  backbox's). Escape or a click closes it.
- `Values the Rules Set`: each `{value.NAME}` the layout shows (and each `unless:` that hides a
  field), the rules that set it (`kit.scoreboard.set("NAME", ...)`, `ppuc.scoreboardSet`) or the
  game kit, and a text for the preview. A value no rule names as written is marked: a rule may
  put its name together at run time, or nothing sets it and the field stays empty.
- `Player and Ball Variables`: `{player.NAME}`, `{ball.NAME}` and the icons' sources, with numbers
  for the preview.
- `Files`: the size, the fields, and the files the layout names (frame, idle picture, font, the
  icons' pictures); a missing one is an error in Issues. `Edit scoreboard.yaml...` edits the
  layout in the tool: `Apply` is one undo step and draws it again. `Files...` goes to the game's
  Media page for the pictures and the font.

The machine's settings are in [Machine](04-machine.md).
