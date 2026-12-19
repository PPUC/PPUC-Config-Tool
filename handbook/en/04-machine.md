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

## VPX table

`VPX Table` on the machine's page is the Visual Pinball X table the playfield page takes its
picture, the positions and the playfield from below from: `From VPX Table` and `Draw Underside`
use it without asking for a file (their menus: `Choose Another Table...`).

- **Copy or reference:** `Choose...` asks. `Copy Into the Project` puts a copy in the project's
  tables folder (`tables/vpx-tables/`, beside a project file `<name> tables/vpx-tables/`): it
  travels with the project folder and, as all of `tables/`, never goes into git.
  `Reference Where It Is` keeps only the path to the file. The box says which it is. A reference
  can be copied in later with `Copy Into the Project`. An unsaved project can only reference.
- **The path:** relative to the project folder where the table lies in it
  (`tables/vpx-tables/...vpx`, `tables/dirty-harry-dirty-harry-lua/...vpx`), else absolute. The
  table is never a file of the project's own, nor of its export to a game folder.
- **Save As:** the project's copies go along to the new place. A table referenced outside the
  project can be embedded there as a copy (`Embed Copies`), or stay a reference
  (`Keep References`).
- **A variant's own:** the same box on a variant's page sets a table in place of the machine's,
  for a variant with a playfield of its own (Trinity).
- **None set:** a variant's table in its table folder is taken; with none at all, the buttons ask.

## Backglass (directB2S)

`Backglass (directB2S)`, below the VPX table on the machine's page, is the B2S backglass the
tables play with in Visual Pinball X.

- **The machine's** is every variant's default: the original table's backglass, for example.
- **A variant's own**, the same box on its page, takes the machine's place: Trinity's custom
  backglass.
- **Which one a table gets**, the first of:
  - the variant's box;
  - a `.directb2s` beside its table in its table folder (`tables/<variant>/`);
  - the machine's box.
- **Copy or reference, Save As:** as for the VPX table. A copy goes to `tables/vpx-tables/`,
  which git ignores.
- **When the table is played:** Visual Pinball X and its B2S plugin, which ppuc loads, find a
  backglass by the table's name. The tool puts the chosen one beside each table of the
  variant's table folder as `<Table>.directb2s`, and sets `B2S=true`. The table package takes
  it along. The game folder and ppuc need nothing else.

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
  further monitors a PUP pack uses by itself. The list is not written to the game folder.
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
