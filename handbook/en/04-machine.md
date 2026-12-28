# Machine

A project is one machine that can run several games ([Games](07-games.md)). The machine is the
same for all of them: the platform, the boards, switches, outputs and LEDs with their numbers and
wiring, the displays, the sound card and how the machine runs. How a game sounds, its attract
mode and its media are the game's ([Games](07-games.md)).

`Machine` at the top of the tree has the main settings itself: the title, the platform, the coin
door switch, the game-on solenoid, whether the boards drive the flippers, and the serial port.
Below it are `Boards`, the boards with everything on them ([Wiring](05-wiring.md),
[Playfield](06-playfield.md)), then its pages and the attract slides ([Slides](11-slides.md)), each in every game
unless it names some.

## Platform and numbers

A switch, coil or lamp has the number PinMAME and the VPX scripts (`WPC.vbs`, `sam.vbs`,
`s6.vbs` ...) know it by, not always the one a manual prints. `Platform` says which system it is:

| Platform | Machines | Game-on solenoid | Number in the switch matrix |
| --- | --- | --- | --- |
| WPC | Williams/Bally WPC | 31 | column x 10 + row |
| DE | Data East | 23 | (column - 1) x 8 + row, 1 to 64 |
| SYS3 | Williams System 3 | 23 | (column - 1) x 8 + row, 1 to 64 |
| SYS4 | Williams System 4 | 23 | (column - 1) x 8 + row, 1 to 64 |
| SYS6 | Williams System 6 | 23 | (column - 1) x 8 + row, 1 to 64 |
| SYS7 | Williams System 7 | 25 | (column - 1) x 8 + row, 1 to 64 |
| SYS11 | Williams System 11 | 23 | (column - 1) x 8 + row, 1 to 64 |
| BALLY35 | Bally AS-2518 | 19 | (column - 1) x 8 + row, 1 to 64 |
| BALLY6803 | Bally 6803 | 19 | (column - 1) x 8 + row, 1 to 64 |
| STERN | Stern MPU-100/200 | 19 | (column - 1) x 8 + row, 1 to 64 |
| NUOVA | Nuova Bell | 19 | (column - 1) x 8 + row, 1 to 64 |
| HANKIN | Hankin | 19 | (column - 1) x 8 + row, 1 to 64 |
| GAMEPLAN | Game Plan | 16 | (column - 1) x 8 + row, 1 to 64 |
| ATARI2 | Atari Generation 2 | 16 | (column - 1) x 8 + row - 1, 0 to 63 |
| ALVING | Alvin G. | 27 | (column - 1) x 8 + row, 1 to 64 |
| SPINBALL | Spinball | 25 or 5 | the manual's switch number, 30 to 97 |
| TAITO | Taito do Brasil | 18 | row x 10 + column - 1 |
| PLAYMATIC1 | Playmatic, first generation | 17 | (column - 1) x 10 + row |
| PLAYMATIC2 | Playmatic, second generation | 8 | (column - 1) x 10 + row |
| PLAYMATIC4 | Playmatic, fourth generation | 1 | (column - 1) x 10 + row |
| ZAC1 | Zaccaria, first generation | 33 | (column - 1) x 8 + row - 1, 0 to 63 |
| ZAC2 | Zaccaria, second generation | 33 | (column - 1) x 8 + row - 1, 0 to 63 |
| INDER1 | Inder, 1979 and 1980 | 9 | (column + 2) x 10 + row - 1, from 30 |
| INDER2 | Inder, from 1985 | 5 | (column + 4) x 10 + row - 1, from 50 |
| PEYPER | Peyper, Sonic, Video Dens | 30 | (column - 1) x 10 + row - 1, from 0 |
| MAC | MAC | 33 | (column - 1) x 8 + row, 1 to 64 |
| CICPLAY | CICPlay | 9 | (column - 1) x 8 + row, 1 to 64 |
| LTD3 | LTD System III | 17 | (column - 1) x 8 + row, 1 to 64 |
| WHITESTAR | Sega/Stern Whitestar | 15 or 48 | (column - 1) x 8 + row, 1 to 64 |
| SAM | Stern SAM | 33 | (column - 1) x 8 + row, 1 to 64 |
| SPIKE1 | Stern SPIKE 1 | 33 | the manual's switch number, nothing converted |
| GTS1 | Gottlieb System 1 | 17 | row x 10 + column - 1 |
| GTS80 | Gottlieb System 80 | 10 | row x 10 + column - 1 |
| GTS3 | Gottlieb System 3 | 32 | strobe x 10 + return, both from 0 |
| CAPCOM | Capcom | 51 | column x 8 + row + 8, the cabinet beside it 1 to 8 |

- **Game-on solenoid:** no manual has it; PinMAME turns it on while a game runs. Choosing the
  platform sets it, unless you had set a number of your own. A ROM game with another one is warned
  about: the high power would stay off.
- **Coils without a game:** the boards cut every coil while the game-on solenoid is off. ROMs kick
  balls then too: out of a lock after the game, or into the trough. So every coil the ROM fires
  itself needs `Runs without game on` (an expert field). The wizard sets it. Flippers, slings and
  jets do not get it. The open coin door cuts all of them.
- **A SAM's game-on solenoid** exists only for ROM versions PinMAME knows. Star Trek needs
  `st_161h`, `st_162` or `st_162h`.
- **Whitestar and Capcom** have the same limit: PinMAME knows the game-on solenoid for some ROM
  versions only. Capcom's are `pmv112`, `pmv112r`, `abv106`, `bsv103`, `ffv104`, `bbb109` and
  `kpb105`.
- **Whitestar:** 15; 48 on the few games with flippers of their own kind (`sega2.vbs`: Apollo 13,
  GoldenEye).
- **Cabinet switches** beside the matrix are 0 and below in PinMAME: a SAM's Back is -3, Minus
  -2, Plus -1, Select 0, slam tilt -6, tilt -7. Enter them so. Hover over a switch's `Number` for
  the platform's list, its flipper buttons included.
- **Flipper buttons** get the numbers of the hint (82 and 84 on most platforms), not those of the
  manual's switch matrix. PinMAME copies them to the switches the ROM reads, and overwrites what
  comes in there.
- **Nuova Bell** games run on Bally's hardware: `NUOVA` has the same numbers as `BALLY35`. A game
  set to `BALLY35` can stay so.
- **Hankin** has a Bally's rows the other way round, so its cabinet differs: tilt 2, start 3, slam
  tilt 9, coin 16.
- **Spinball:** 25; Bushido has 5.
- **Atari** is `ATARI2` for the second generation only (Superman, Hercules, Road Runner). PinMAME
  knows no game-on solenoid for the first.
- **Taito do Brasil:** not for the Mr. Black with a Z80 (`mrblkz80`), which has other numbers. The
  ROM needs no flipper buttons: give them a number of your own from 200 to 239.
- **Playmatic** has a platform per generation:
  - `PLAYMATIC1`: Space Gambler to Party (1978 and 1979), Sonic's Third World and Night Fever.
  - `PLAYMATIC2`: Antar to Mad Race, Sonic's Storm.
  - `PLAYMATIC4`: Nautilus and later, Flashman, Terrific Lake, Rider's Surf, Iron Balls.
  - Spain 82 and Meg-Aaton are the third generation, whose game-on solenoid is not known.
  - With `PLAYMATIC2` and `PLAYMATIC4` the flippers stay live 0.2 seconds longer after a game or a
    tilt. PinMAME reports the game-on solenoid with gaps, and ppuc has to bridge them.
- **Zaccaria** has two platforms:
  - `ZAC1`: Winter Sports to Locomotion (1978 to 1981).
  - `ZAC2`: Soccer Kings and later (from 1982).
  - The machines have no game-on solenoid. ppuc makes up number 33 from what the ROM does, so 33 is
    not free for a coil of your own.
- **Inder** has two platforms:
  - `INDER1`: Centaur, Topaz and Skate Board (1979 and 1980).
  - `INDER2`: Brave Team and later (from 1985). The flippers stay live 0.2 seconds longer after a
    game or a tilt, as on the later Playmatics.
- **Peyper:** `PEYPER` is also for the Sonic games from 1985 on (Odin De Luxe, Gamatron,
  Solar Wars, Pole Position, Star Wars, Hang-On) and Ator by Video Dens. It is not for Sir
  Lancelot, which has other hardware.
- **MAC and CICPlay** are two platforms, with tilt and slam tilt the other way round. A MAC has a
  game while its solenoids 9 and 15 are both on. ppuc makes up number 33 from them, so 33 is not
  free for a coil of your own.
- **LTD:** `LTD3` is System III only (up to the three player Cowboy Eight Ball, and Zephy). On
  System 4 the ROM drives the flippers itself and PinMAME knows no game-on solenoid.
- **Gottlieb System 80, Spinball and Playmatic:** some buttons beside the matrix have another number here than
  in the VPX script, for example a System 80's slam tilt 69 instead of -1. ppuc reaches them by the
  number in the hint only. The same holds for the flipper buttons of `INDER1` (131 and 133) and
  `PEYPER` (101 and 103).
- **Lamps** are numbered (column - 1) x 8 + row from 1. WPC has column x 10 + row, SPIKE 1 the
  manual's number. Gottlieb counts from 0: System 80 straight on, System 3 strobe x 10 + return.
  Taito do Brasil has strobe x 10 + line, from 0.
- **In the game folder** the cabinet switches are 240 (0), 241 (-1), 242 (-2) ... 255 (-15), and so
  in the rules and ppuc's logs. A project may hold either; -3 and 243 are the same switch.
- **Switches of your own** the ROM never sees: 200 to 239. On a platform whose ROM reads no coin
  door switch, a door switch wired to a board is one of these.

## Original lamp matrix

A board of the type Out_8x10 runs the machine's own lamp matrix. Its 8 `Hi` outputs are the supply
columns, its 10 `Lo` outputs the ground rows.

- **Position:** column x rows + row, from 0. The tool fills it in from the lamp's number, also when
  the number or the matrix's rows change.
- **`Columns`** says at which end of the board the machine's first column is, the yellow-brown wire:
  - `From Hi_8 (connector 18) to Hi_1`: the machine's own connector in the board's socket, for a
    Stern SAM or a WPC. The tool proposes it for these two.
  - `From Hi_1 (connector 11) to Hi_8`: the columns wired one by one in that order.
  - The lamps follow when you change it.
- **A Stern SAM and a Whitestar** have 10 rows and count along them: lamps 1 to 8 are the first row.
  With the columns from Hi_8, lamp 1 is at position 70, lamp 8 at 0, lamp 9 at 71.
- **WPC, Williams System 3 to 11 and Data East** have 8 rows and count along the columns.
- **Other platforms:** enter the position yourself, from the manual's lamp matrix chart.
- **A position of your own** stays when the number changes, for a matrix wired another way. A
  warning tells how many lamps are not where their number says.
- **Mirrored lamps:** if lamp 24 lights instead of 17, and 23 instead of 18, `Columns` has the wrong
  end.
- **`Positions From the Numbers`** below the matrix's settings puts all its lamps in place at once,
  for a project from before.

This is for the wires of the original matrix only. An LED on a string has its place on the string,
and a lamp on an output of its own has its connector.

## GI on Outputs

GI made of bulbs or a plain LED strip hangs on an ordinary output, not on an LED string. Such an
output has the type `gi`:

- **Number:** the GI string it follows, 1 to 5.
  - A Stern SAM and a Whitestar have one relay for all of the GI: string 1.
  - A WPC has five strings.
  - Everywhere else string 1 is always on.
- **Several circuits:** give each of them an output of its own, with the same number. They switch
  together.
- **Power:** how bright the GI is. An output is on or off; a WPC's dimming needs LED strings.
- **Direct current:** a board cannot switch the alternating current a machine's transformer
  supplies its GI with. Use a DC supply.

## RGB inserts and lamps above 255

Later machines light some inserts with an RGB LED: the ROM drives it with three lamps, one each
for red, green and blue. A Stern SAM has the numbers from 81 up for its LED boards; Tron's ramps
are 101, 102, 103 and 104, 105, 106.

**An LED that mixes three lamps:** choose the LED on its string and fill in

- `Red from lamp`: the lamp that lights the red. The two others appear then, and `Number` and
  `Color` go: they do not apply.
- `Green from lamp` and `Blue from lamp`: the two others.

Each color is on or off as its lamp is, so the LED shows eight colors.

**`Mixed colors`** is for inserts that also show orange, pink or turquoise. The levels the ROM
gives the three lamps then make the color, in four steps for each:

- **On and off** stay as fast as for any lamp. An insert that goes off never waits for a color.
- **Each change of color** is a short message of its own. In play there are few; in a colorful
  attract mode some colors come a few tenths of a second late.
- **How bright** a color is does not change: a ROM that fades an insert makes it switch.
- **Firmware 0.5.11** or later is needed on every board of the machine.
- **It counts as one lamp**, not three, towards the 256 a machine may have.

- **Going back:** clear `Red from lamp` and the other two; the number and the color are there
  again.
- **Firmware 0.5.16** or later is needed on the board of an LED without mixed colors. With an
  older one it stays dark.
  `Run -> Boards...` says so.
- **`ppuc.setLampColor`** in a rule does not change such an LED: its lamps are its color.
- **The lamp test** shows the three lamps one after the other.

**Lamps above 255** (a Star Trek LE goes up to 339) are entered as they are. The number stays the
same in the project, the rules and the logs, and needs no new firmware.

- **At most 256 lamps** in one machine, whatever their numbers; more are an error.
- **In the virtual machine's list of frames** such a lamp has another, free number: the one it has
  on the bus.

## Assets: default and per variant

The files a machine plays with but git never keeps are chosen one way, each in a box of its own
on the machine's page and on each variant's page:

- **VPX Table:** the table, also what `From VPX Table` and `Draw Underside` on the playfield
  page take without asking (their menus: `Choose Another Table...`).
- **Backglass (directB2S):** the B2S backglass.
- **PUP Pack** and **AltSound Pack:** a pack's folder.
- **ROM:** the ROM's zip.

**On the machine** each box is the default of every variant.

- **Copy or reference:** `Choose...` asks. `Copy Into the Project` puts a copy in the project's
  tables folder (`tables/vpx-tables/`, beside a project file `<name> tables/vpx-tables/`): it
  travels with the project folder and, as all of `tables/`, never goes into git.
  `Reference Where It Is` keeps only the path. A reference can be copied in later with
  `Copy Into the Project`. An unsaved project can only reference.
- **The path:** relative to the project folder where the file lies in it, else absolute.
- **Save As:** the project's copies go along to the new place. Files referenced outside the
  project can be embedded there as copies (`Embed Copies`), or stay references
  (`Keep References`).

**On a variant** each box has three states:

- **Inherit** (nothing chosen): the box says what the variant plays with.
- **Its own:** chosen here, as on the machine. `Inherit` takes it off again.
- **Deactivated:** `Deactivate`: none for this variant, whatever the machine has. Trinity has no
  ROM; a variant may play without the PUP pack the machine has.

**What a variant plays with**, the first of:

1. its own box (`Deactivated` wins over everything);
2. its own files of the kind: a `.vpx` or `.directb2s` beside its table in its table folder, a
   pack or ROM imported on its `Media` page (the pack editors work on these);
3. the machine's box;
4. the machine's own files of the kind.

A custom game (engine `script`) has no ROM unless its box names one.

**Where it goes** when the project is saved, a table is played or exported, the variant's game
folder or table folder is written:

- the table at the top of its table folder, the backglass beside it under the table's name (as
  Visual Pinball X and its B2S plugin, which ppuc loads, find it);
- the ROM as `pinmame/roms/<ROM>.zip`, under the ROM's name whatever its file is called. The ROM
  box warns when the names differ, and on a ROM variant without a ROM;
- the AltSound pack below `pinmame/altsound/<ROM>/`, the PUP pack below `pup/pupvideos/<ROM>/`
  (in a table folder `pupvideos/<ROM>/`);
- `B2S`, `PUP` and `AltSound` in `ppuc.ini` follow from what is there.

These are the places the variant's own files have always had: ppuc and libppuc read the same game
folder as before.

## Displays, Operation


The settings ppuc-pinmame reads from the game folder's `ppuc.ini` are on pages by task, not in
one form by file. The machine's:

- `Displays`: what is attached to the machine. With `Show all settings`, `Rounded DMD corners`
  and `Stream the display (Remote Backbox)`, the address a remote backbox receives the display
  at; below it in the tree every display, a page of its own: each DMD (ZeDMD on USB, over WiFi or on
  SPI, Pixelcade, PIN2DMD, PinDMD3) and the `Backbox Screen`, the LCD in the backbox (which
  screen, its size). A machine may have several DMDs, of different makers. `Attached` at the top
  of a DMD's page says whether the machine has it (its `Enabled`); one that is not is grey in the
  tree and stays there to be switched on. Not set, ppuc's default applies: a ZeDMD on USB is
  attached, the others are not. `Monitors`, first below `Displays`, lists the machine's monitors
  by the screen number ppuc gives them, with a name and a size: usually the large backbox monitor
  with the translite, a B2S backglass or a PUP pack, and often a second one for a virtual DMD.
  The backbox screen and each game's virtual DMD then choose their screen from them by name;
  further monitors a PUP pack uses by itself. `PUP window` says which of a PUP pack's windows
  a monitor shows (Backglass, Score view (FullDMD), Topper): `Export To USB Stick...` converts
  the PUP packs for them ([Media](10-media.md), Converting a PUP pack for a machine). The list is
  not written to the game folder.
  Which of them a game uses, and whether it shows a virtual DMD
  or its scoreboard on the backbox screen, is the game's ([Games](07-games.md), Displays).
- `Operation`: the serial line, the boards' timing, ball search, the coin door, NVRAM, firmware
  updates, the service tools, the sound card's rate.

A game's are on its variant ([Games](07-games.md)):

- `Packs and Rules`: the ROM's packs, colorization, the rules, the NVRAM.
- `Displays`: which of the machine's displays the game uses.
- `Sound`: the levels, the music's gap, the speech.
- `Attract Mode`: the slides on the backbox screen.
- `Start Menu Card`.

 Every setting of `ppuc.ini` is on one of
these pages; there is no page of the file as it is. A setting left empty
is not written, and ppuc uses its own default; the grey text is the value ppuc's reference file
gives as an example, which is often the default. Hover over a setting for what it does.

## Shared files

`Shared Files` holds the files of the machine every variant takes into its game folder: often
the playfield picture, and in an older project the translites and the music. A variant leaves a
shared file out on its own `Media` page, or puts a file of its own by the same name in its place
([Media](10-media.md)).

## Manual and sources

`Manual and Sources`, the machine's last page, keeps what is known about the original game, for
whoever works on it. Reverse engineering a ROM and writing rules for a game lean on it: the
manual's switch, lamp and coil tables are where the wiring starts, its adjustments and rule pages
say what the ROM should do, and players' rule sheets and strategy guides say what it does in play,
often with values the manual leaves out. Nothing on the page goes into the game folder.

- `Original Manual`: the manual of the original machine, the operations, service or parts manual
  or the schematics. `Add Manual File...` takes a scan (PDF or pictures) into the project,
  `Add Link` adds a row for where it is on the web; a row may have both. `Link Local File...`
  links a scan on this computer instead, one too big or not free to share: it stays where it is,
  is not copied into the project and opens only on a computer that has it there. Until there is
  one, the overview's first step asks for it.
- `Rule Sheets, Tips and Strategies`: what the game does and how to play it: rule sheets,
  strategy guides, players' tips, cheat sheets, easter eggs. Each is a link, a document of the
  project, or both, of the kind `Rule sheet`, `Tips and strategy` or `Other`.
- `Other Documents`: the project's other files, the author's handbook, lists of names, notes.

Every manual and source has a `Tag` to cite it by, `M1` for a manual and `R1` for a rule sheet as
they are added, so that a rule's notes or the author's handbook can say where a value comes from
("R2: 10M at the right orbit"). Write in `Note` how far to trust it and as of when: a rule sheet
older than the ROM may describe values the ROM changed, and sources disagree. Double-click a row's
file, or `Open`, to see it; a link opens in the browser, a link to a file of this computer
(`file:`, or a path such as `/...` or `~/...` typed as the link) in the system's viewer. `Remove` takes a row out, and its file
with it unless another row names it. The library shows the files as the original manual or the
source they are.

## Handbooks

A project has two kinds of handbook, both Markdown files. The **author's handbook**, a `.md`
among the `Other Documents`, says how the game is made: the names, where each rule comes from,
how to run and test it; it is not exported. A variant's **player handbook** is `HANDBOOK.md` among
the variant's own files (its `Media` page) and says how its game plays; it goes into the variant's
game folder. The box `Handbooks` on the `Machine` page lists the author's handbook and every
variant's player handbook, a variant's own page its player handbook; `Open` shows one in a window
beside the editor, and `Open in Default App` there hands it to the system's viewer. Pictures the
Markdown names by a path beside it (`![Lamps](handbook/lamps.jpg)`) show in the window. `Export
PDF...` writes the handbook as an A4 PDF laid out for print: a picture before the first heading is the cover, alone on the first
page; a chapter (`##`) starts on a new
page; a picture taller than wide (a map beside the text) floats right at the start of its
section, the text running round it, and that section starts on a new page; other pictures are
centred, at most about half the width; a table that would run over a page break starts on the
next page. Links to a heading (`[Ranks](#3-ranks)`, the anchor as GitHub makes it) jump to it
in the PDF. Where there is none
yet, the box says where it goes. The library names both.

## Settings in tiers

A page shows what a game needs and what changes how it plays; the settings in bold are the ones
a game needs (the ROM, the engine, its packs, the DMD). `Show all settings` adds the expert ones:
paths the game folder implies, timings, firmware updates, rendering details. The box says how
many are hidden, and the tool remembers the choice. A setting with a value is shown either way, unless the value is ppuc's own default: a game
imported from config-tool has every key written with its default, and those count as not set.

## Diagnostics for one run

Diagnostics are not part of a project: the debug output, the bench tests, `NoSound`,
`SwitchMonitor` and the like are chosen for one run in the Play dialog ([Project Files](02-project-files.md), Playing from the tool).
One a project sets anyway, an imported game's for example, is listed under `For one run only`
to be cleared, and the checks warn about it: saved, it applies on every start of the machine.

## Only the PPUC package

A game is a PPUC package: a table folder with the game in `ppuc/<game>/`, whose folders say where
its files are (`io-boards.yaml`, `pinmame/`, `rules/`, `music/`, `translite-on.*`, `pup/`).
Older layouts are not supported, and the path settings they needed are not offered:
`[Paths]` ConfigFile, Rom, Serial, PinmamePath, Rules, MusicFiles, Translite, TransliteAttract
and `[Runtime]` AltSoundFolder, PUPFolder. Opening or importing a game that has them takes them
out and says so: `[Paths] Rom` becomes `[Game] Rom` and `[Paths] Serial` the machine's serial
port where those are not set; the others are dropped. Save the project afterwards.

## From config-tool

A game imported from config-tool has every setting written, with config-tool's defaults, because
config-tool wrote them all. Settings in the file that ppuc's reference does not know are listed at
the end of `Operation` (the machine's) or `Packs and Rules` (a variant's), under `Not in ppuc's
reference`.
