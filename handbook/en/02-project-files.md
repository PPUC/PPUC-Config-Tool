# Project Files

A game is one file, its project file: `<game>.ppuc`. Every save writes it.

Inside, it is a zip archive with two parts:

- **The game folder**: `io-boards.yaml`, `game.yaml`, `ppuc.ini`, `rules/`, and the ROM,
  translites, music and packs. Unzipped, this is a folder `ppuc-pinmame --game` runs. The tool
  writes these files again from the project on every save, so edit the project, not them.
  When one of them was changed outside the tool, opening the project says so.
- **The project**, in `project/`: every board, switch, output, LED string and rule as an entry of
  its own, with an ID it keeps for its whole life, who changed it last and when. Working on a game
  together will be built on this.

### Saving and exporting at a glance

Saving writes the project, which you keep working on. Exporting writes game folders to play,
without the project.

| Menu | Writes | For |
|---|---|---|
| `File -> Save As...` | a project file `<game>.ppuc`, media inside | one file to keep or copy; a machine runs it as it is (Running it) |
| `File -> Save As Project Folder...` | a project folder, and its table folders in `tables/` | a git repository (Project folders, Table folders) |
| `File -> Save` | the project file or folder that is open | |
| `File -> Export...`, One variant for the machine | one variant's game folder, or a zip of it | a machine with an older ppuc, the game alone (Exporting a game) |
| `File -> Export...`, All variants with the start menu | a games folder for `ppuc-menu`, a folder per variant | the start menu |
| `File -> Export...`, A custom game for Visual Pinball X | the game in `ppuc/` beside a table of your choice | a VPX table outside the table folders |
| `File -> Export...`, A table package | a variant's table folder as a zip | passing a game on, for VPX and for a machine |
| `File -> Export To USB Stick...` | every variant with the start menu into the stick's games folder | the machine (On the machine's USB stick) |
| `Run -> Play With ppuc-pinmame...` | the variant into a run folder of its own, then starts it | playing on this computer (Playing from the tool) |
| `Run -> Play In Visual Pinball X...` | the variant's table folder, then starts VPX on it | playing in VPX |

An export into a folder that holds the game already keeps what the machine wrote there
(`state/`). The command line (`ppuc-config`) has each of them; see the end of Table folders.

The author's own files stay in the project and out of every export, game folder and table
folder. These are:
- scripts: `.py`, `.sh`, `.bat`, `.ps1` and the like, a script that painted the scoreboard's
  pictures, say (ppuc plays Lua only);
- spreadsheets and documents: `.xlsx`, `.ods`, `.docx`;
- source files of pictures, sounds and videos: `.psd`, `.xcf`, `.kra`, `.blend`.

A copy an older export left in a table folder's game folder goes on the next save.

A save that takes a while (media to copy, table folders to write) shows a progress bar: it
names what is written now, a file or a table folder, and moves a step for each. The window
waits until the save is done.

### Project folders

A project can also be a folder: the project file unpacked, the same entries as files. It is meant
for keeping a game in a git repository, where each change shows as a readable diff, and a rule
is a `.lua` file of its own in `project/rules/`.

- `File -> Save As Project Folder...` saves into an empty folder, or into a project folder again.
  `Save` then writes into the folder.
- `File -> Open Project Folder...` opens it (the folder with `project/manifest.json`), or the
  one project folder right inside the folder chosen: a game repository with its project in a
  subfolder (`PPUC_Game_Congo/Congo`) opens by choosing the repository.
- The tool knows its own files by the list in `project/manifest.json`, and takes everything in
  `project/media/` as the project's too (a manual or a variant's file added there by hand or by a
  script). Everything else in the folder is left alone: a repository's README and tools, `.git`, hidden files. What the project no
  longer has (a removed rule, a file) is deleted on the next save. A file whose content is the same
  is not written again.
- A rule's Lua edited in the folder, with an editor or by a script, is what the next opening
  reads. The generated files (`io-boards.yaml`, `rules/`, ...) are written again from the project,
  as in a project file.
- Changed by another program while it is open here – Claude Code, `git pull`, `ppuc-config
  add-rule`, an editor –, the project folder (or project file) is noticed: when the window comes
  to the front, and while it is in front when the folder changes. The tool asks: `Reload` takes
  the changes (and loses the edits made here that are not saved), `Keep This Version` goes on with
  the window's. `Save` never writes over such a change without asking: `Save Over Them`, `Reload`
  or `Cancel`.
- `ppuc-config import <project file> <folder>` turns a project file into a project folder, and
  `ppuc-config import <folder> <file>.ppuc` the other way round.

### Table folders

The large files a game plays with are not kept among a project folder's files, so that a
repository holds the game and not gigabytes of media: the Visual Pinball X table (`.vpx`) and its
backglass (`.directb2s`), the ROM, the PUP and AltSound packs, and the music. A project folder keeps them
in `tables/` beside `project/`, one *table folder* per variant, laid out as Visual Pinball X
keeps a table with everything it plays with:

```
tables/dirty-harry-trinity/
  ppuc_trinity.vpx                   the table
  ppuc_trinity.ppuc.yaml             plays the custom game in place of the table's ROM
  ppuc/trinity/                      the variant's game folder: ppuc.ini, rules/, music/, ...
  pinmame/altsound/ppuc_trinity/     the AltSound pack (pinmame/roms/ for a ROM variant)
  pupvideos/ppuc_trinity/            the PUP pack
```

- Every save writes each variant's table folder: the game folder in `ppuc/<name>/`, named after
  the variant alone (the table folder carries the machine's name), the ROM and the packs where VPX's PinMAME, AltSound and PUP plugins look for them. A table folder is ready
  to play: open its table in Visual Pinball X, or start it with ppuc-pinmame.
- The machine's own media (music for every variant) is kept in `tables/shared/`, and each
  variant's table folder gets a copy.
- Visual Pinball X's settings for the table, `<table>.ini` beside the `.vpx` (VPX lays it over
  its own settings, for example the table's window sizes), are not a local file. Add it on the
  variant's `Media` page as `ppuc_trinity.ini`: the project keeps it (in git), and every save
  writes it beside the table.
- A custom game with a scoreboard gets `Priority.PPUC_Scoreboard = 100` in `[Backglass]` and
  `[ScoreView]` of that file, written by every save, with or without one of yours. PPUC's
  scoreboard draws the B2S and PUP's scenes itself, so it must come before their renderers;
  many cabinets rank PUP's above every other. A priority your file sets stays.
- `tables/` ignores itself for git (its own `.gitignore`). Files are copied there, and copied
  again only when they changed.
- A file put into a table folder by hand (a video into `pupvideos/<rom>/`, a table) is the
  project's on the next opening, as a file added on the `Media` page. What the project no longer
  has is removed on the next save; what VPX or a machine writes while playing (`cache/`, NVRAM,
  `state/`) stays.
- A table folder is named after the machine's title, the variant's and its ROM. When one of them
  changes, the next save renames the table folder and its game folder, with everything in them:
  the table, the ROM, the packs, NVRAM. A title changed in `project/game.json` before
  `ppuc-config save` is no different.
- A project file (`.ppuc`) keeps its media inside, as before; its table folders, written when it
  plays in VPX or is exported as a table package, are in `<name> tables/` beside it.

On the command line, `ppuc-config export <project> <folder> --variant <title>` writes one
variant's game folder, `ppuc-config stick <project> <games folder>` what `Export To USB Stick`
writes, `ppuc-config vpx <project> <table.vpx> --variant <title>` a custom game beside a
Visual Pinball X table, and `ppuc-config table <project> [<package.zip>] --variant <title>` a
variant's table folder, or with a `.zip` its table package (`--without-packs` for the small one).
`ppuc-config save <project>` opens
and saves a project file or folder as `File -> Save` does, so that files put into a table folder
by hand become the project's; `ppuc-config add-variant <project> <game> [--title <title>]` adds
another game of the machine as a variant, as `File -> Add Variant From...` does.
`ppuc-config new-variant <project> --title <title> [--rom <name>]` adds a ROM-less game on the
kit, its game flow on (`--rom`: the ROM name a VPX table asks for), and `ppuc-config add-rule
<project> --title <title> [--variant <title>] [--role game|effect] [--weight <n>]` a Lua rule,
printing the file to write its Lua into. `ppuc-config addon <project> [<add-on folder or zip>]
[--variant <title>] [--kit <ppuc's lua/kit>]` lists the project's kit add-ons, or adds or updates
one and with `--variant` makes that variant use it (`--remove <name>` takes one out). A component a command changes is stamped with
`--author <name>`, or with the login name without it.

### With Claude Code

A project folder in a git repository can be worked on with Claude Code or another coding agent.
Two kinds of files tell the agent how the project works. They go into the repository: the
folder with `.git` above the project folder, else the project folder itself.

- **`AGENTS.md`:** the project's working rules and how its parts fit together. The project is
  the truth, new parts go through `ppuc-config`, sources are cited by their tag, the two
  handbooks are kept with the rules. It also covers machine and variants, VPX tables and
  backglasses, the boards and their wiring, and the GI. It links the chapters of this handbook
  rather than repeating them.
- **Three skills** under `.claude/skills/`, the steps PPUC games are made by:
  - `reverse-engineer-rom`: from a ROM and its manual to a machine and a Lua game in the
    project, with wpc-re;
  - `fill-gaps-from-sources`: what the rule sheets and tips on `Manual and Sources` describe
    that the Lua game does not do yet;
  - `add-mode`: a new mode from what the author asks for, the player's handbook first, then the
    Lua rule, a test and `ppuc-config check`.

**When the tool writes them:**

- **A new project:** when it is first saved as a project folder.
- **Opening a project folder** whose repository has no `AGENTS.md`: the tool offers to write
  them, once. Answer No and it does not ask again for that repository.
- **`File -> Write Agent Files (AGENTS.md, Skills)...`:** writes the skills again as the tool
  has them now. An `AGENTS.md` that is there is kept.
- **The command line does the same:** `ppuc-config agents <project folder> [<repository>]`,
  and with `--update` the skills again.

`AGENTS.md` is yours once written: change it as the project needs. The tool never overwrites
it. The skills are the tool's.

## Running it

A machine runs the project file as it is: copy `flash.ppuc` into the games folder of the stick
(`ppuc-menu` lists it as a game) or start `ppuc-pinmame --game flash.ppuc`. ppuc unpacks the game
folder beside it, into a hidden folder `.flash.ppuc.game/`, and runs that; the project part stays
in the file. Copying a new version over the old one keeps what the machine wrote while it ran
(high scores, adjustments, PinMAME's memory): ppuc only replaces what changed in the package.
`File -> Export...` is there for a machine with an older ppuc, a game folder without the project,
the start menu with every variant, and Visual Pinball X.

## On the machine's USB stick

On a cabinet with zedmdos, everything but the USB stick is read-only, and ppuc writes into the
game's folder (its `state/`, PinMAME's memory, an unpacked package): the games belong on the stick.
`File -> Export To USB Stick...` asks for the stick's top folder and writes every enabled variant
into its games folder, a folder each with its start menu card, for `ppuc-menu`. The games folder is
`ppuc` unless `Settings -> Run` says otherwise (zedmdos mounts the stick as `/userdata` and runs
`ppuc-menu --games-dir /userdata/ppuc`). Exporting again replaces what the tool writes and keeps
what the machine wrote.

## Playing from the tool

`Run -> Play With ppuc-pinmame...` (Ctrl/Cmd+R) runs a variant on this computer: on the boards
through a USB-RS485 adapter (choose its serial port, `/dev/cu.usbserial-...` on macOS), on the desk
(no boards, a ball model answers the coils; for a custom game), or with no boards at all. The tool
exports the variant into a folder of its own, kept between runs so that its `state/` stays, and
starts `ppuc-pinmame`. Its output shows in a window; `Stop`, or closing the window, ends it.

`For this run only` in the same dialog passes diagnostics to this one run, as ppuc-pinmame's
options: logging switches, coils, lamps, effects, sound commands or bus errors, the switch monitor
on the backbox, no sound, or a test mode (switch, coil, lamp, GI, flasher or LED string test,
each one chosen in turn with `Choose each one`) instead of the game. Nothing is chosen when the
dialog opens, and nothing of it goes into the project.

`Run -> Play In Visual Pinball X...` plays a custom game on a VPX table. The table in the
variant's table folder is chosen for you: the game is written there with its packs, and VPX
starts with it. Another table can be chosen (the tool remembers it for the variant): the game then
goes into `ppuc/` beside it with `<table>.ppuc.yaml` (see Exporting). VPX's PPUC plugin must be
enabled there.

Where `ppuc-pinmame` and Visual Pinball X are is set in `Settings -> Run`; left empty, the tool
takes the ones on the PATH, and Visual Pinball X from Applications on macOS. ppuc-pinmame is not
part of the tool, nor is Visual Pinball X: the ones you built or installed are used. Each play
dialog shows which and has `Choose...` beside it; a program chosen there is kept, as if set in
Settings, and `Play` waits until it is one that runs. A *VPX settings
folder* there starts VPX with `-PrefPath` on it: a VPinballX.ini of its own with the PPUC, PUP
and AltSound plugins enabled, and the PPUC plugin in its `plugins/ppuc`, so VPX's usual settings
stay as they are.

**Installing the plugin.** `Run -> Install PPUC Plugin Into Visual Pinball X...` puts VPX's PPUC
plugin in place. Choose the plugin zip of a ppuc release
(`ppuc-vpx-plugin-<version>-<platform>.zip`), or the `plugin.cfg` of an unpacked one. The tool then:

- copies the plugin into `plugins/ppuc` of VPX's settings folder: the *VPX settings folder* of
  `Settings -> Run`, or else VPX's usual one (`~/Library/Application Support/VPinballX/10.9` on
  macOS, `%APPDATA%\VPinballX\10.9` on Windows, `~/.local/share/VPinballX/10.9` on Linux)
- switches the PPUC, PUP and AltSound plugins on in its `VPinballX.ini`, puts PPUC's
  scoreboard first on the Backglass and ScoreView windows (`Priority.PPUC_Scoreboard = 100`),
  and keeps the old file as `VPinballX.ini.bak`

Quit VPX before, as it writes its settings when it quits. Its usual settings folder is there
once VPX has been started; the plugin needs VPX 10.9 or newer. VPX's own app stays as it is.

Without the tool, the plugin zip does the same with its own installer: `install.command` on
macOS, `install.bat` on Windows, `install.sh` on Linux.

## Opening

`File -> Open...` opens a project file. It also opens a zipped game folder, and
`File -> Import Game Folder...` a game folder on disk (the folder with `io-boards.yaml`): the game
is imported, and `Save` asks where its project file goes.

An import reads `io-boards.yaml`, and `game.yaml`, `ppuc.ini` and `rules/*.lua` when they are
there. Every other file of the folder comes along as it is, except what a machine writes while it
runs (`state/`, and PinMAME's `nvram`, `cfg`, `snap` and `sta`). Older game folders have their
tilt, ball save and `emGame` settings in `io-boards.yaml`; they move to `game.yaml`. What the
import changed is listed after opening.

## Several projects

Every project opened, imported or made new joins the ones already open: each has a root of its
own in the tree, its name in bold. Choosing a part of a project makes it the active one; the
form, `Save`, undo and the issues are that project's. A project file that is open already is
only selected. Copy and paste work between the projects.

`File -> Close Project` (Ctrl/Cmd+W), or `Close Project` in the menu of a project's root, closes
the active project and takes it out of the tree, after asking about unsaved changes.

The project files open when the tool is quit are opened again at its next start, the active one
active again. A game that was imported or made new and never saved has no file yet; quitting
asks whether to save it. A project folder that is no
longer where it was (moved into a repository's subfolder) is not opened again; the status bar
names it.

## Importing from config-tool

`File -> Import config-tool Download (.tar.gz)...` imports either of config-tool's two
downloads as it was downloaded, without unpacking it first:

- the game folder (`PPUC_Game_Folder_<game>_<uuid>.tar.gz`), imported as a game folder;
- the game's content (`<Game>_<uuid>.tar.gz`), imported as below.

`File -> Open...` opens them too. The download is unpacked into a temporary folder that is
removed when the window closes; save the project before.

`File -> Import From config-tool Content Folder...` imports a game from config-tool's content
export already unpacked: the `content` folder with `node`, `media` and `file` in it (as in the
game folders of `ppuc_games`). When the export holds more than one game, choose the one to
import: config-tool's exports sometimes carried another game along.

The import does what config-tool's export did: connector pins become GPIOs, the game's ppuc
settings become `ppuc.ini` (every key, with config-tool's defaults), and the ROM, translites,
colorization and music go where config-tool put them in a game folder, the music with its
titles and credits (see [Media](10-media.md)). The roles config-tool
gave devices (trough, tilt, trough kick, ...) become the switches and coils `game.yaml` names.
Every board, switch and LED keeps the ID it had in config-tool.

What the import could not carry over is listed after it: any field it does not know (from an
older config-tool, for example), and a file the content export has no data for. Check that list before you rely on the game.

## Exporting a game

`File -> Export...` (Ctrl/Cmd+E) writes game folders alone: no project, no history. It asks what
to export:

- **One variant for the machine**: the game folder of the chosen variant, into a folder (for
  example the `ppuc` folder of a USB stick) or, with `As a zip`, a zip archive.
- **All variants with the start menu**: a games folder for `ppuc-menu`, a folder for each enabled
  variant ("dirty-harry", "dirty-harry-trinity"). All have the same wiring; each has its start menu
  card, and where the card has no title or order, the variant's name and its place in the project
  are used.
- **A custom game for Visual Pinball X**: choose the table (`.vpx`). The game folder goes into
  `ppuc/` beside the table, and `<table>.ppuc.yaml` beside it makes ppuc's VPX plugin play the
  game in place of the table's ROM. The ROM name the table asks for and the AltSound hardware are
  the custom game's own when it sets them (a ROM name of its own keeps its PUP and AltSound packs
  apart from the original's, and its table's script asks for that name), else the original ROM
  variant's; the coin door switch comes from the machine. Only custom games play in VPX:
  there, PinMAME runs the original ROM itself.
- **A table package**: the variant's table folder (see Table folders) as a zip to pass on, one
  folder in it with the table, its backglass, the packs and the game: what the project writes
  there and nothing else. Left out are:
  - what VPX or a machine wrote while playing (`cache/`, `user/`, NVRAM, `state/`, logs,
    `<Table>.info`);
  - files the project does not know, a backup copy of the table say;
  - the ROM, which is the manufacturer's: a player brings it, as for any table.

  Unzipped beside other tables, it plays in Visual Pinball X with ppuc's plugin; a machine runs it
  with ppuc-pinmame. The project has to be saved first, since the table folders are beside it.

  `Without packs` leaves out the PUP and AltSound packs too. The package is much smaller, and
  enough for someone who works on the rules: they open the zip in
  [VPX in the browser](https://ppuc.github.io/vpinball-web/) or unzip it for their own VPX. The
  game plays without its videos and AltSound.

  Tables, backglasses and media are often the work of others: ask before you pass them on.

Exporting into a folder that already holds the game replaces the generated files and the rules and
leaves everything else, such as the machine's `state/`, alone.

## Disabled devices

A device can be switched off with `enabled: false`. It stays in the project and is left out of
the game folder; so is everything on a board that is switched off.
