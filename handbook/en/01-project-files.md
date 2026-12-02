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

## Running it

A machine runs the project file as it is: copy `flash.ppuc` into the games folder of the stick
(`ppuc-menu` lists it as a game) or start `ppuc-pinmame --game flash.ppuc`. ppuc unpacks the game
folder beside it, into a hidden folder `.flash.ppuc.game/`, and runs that; the project part stays
in the file. Copying a new version over the old one keeps what the machine wrote while it ran
(high scores, adjustments, PinMAME's memory): ppuc only replaces what changed in the package.
`File -> Export Game To Folder` and `Export Game As Zip` are still there for a machine with an
older ppuc, and for a game folder without the project.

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
asks whether to save it.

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
titles and credits (see [Media](06-media.md)). The roles config-tool
gave devices (trough, tilt, trough kick, ...) become the switches and coils `game.yaml` names.
Every board, switch and LED keeps the ID it had in config-tool.

What the import could not carry over is listed after it: any field it does not know (from an
older config-tool, for example), and a file the content export has no data for. Check that list before you rely on the game.

## Exporting a game

`File -> Export Game To Folder...` writes the game folder alone, for example into the `ppuc`
folder of a USB stick: no project, no history. Exporting into a folder that already holds the game
replaces the generated files and the rules and leaves everything else, such as the machine's
`state/`, alone. `File -> Export Game As Zip...` writes the same as a zip archive.

## Disabled devices

A device can be switched off with `enabled: false`. It stays in the project and is left out of
the game folder; so is everything on a board that is switched off.
