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

## Opening

`File -> Open...` opens a project file. It also opens a zipped game folder, and
`File -> Import Game Folder...` a game folder on disk (the folder with `io-boards.yaml`): the game
is imported, and `Save` asks where its project file goes.

An import reads `io-boards.yaml`, and `game.yaml`, `ppuc.ini` and `rules/*.lua` when they are
there. Every other file of the folder comes along as it is, except what a machine writes while it
runs (`state/`, and PinMAME's `nvram`, `cfg`, `snap` and `sta`). Older game folders have their
tilt, ball save and `emGame` settings in `io-boards.yaml`; they move to `game.yaml`. What the
import changed is listed after opening.

## Exporting a game

`File -> Export Game To Folder...` writes the game folder alone, for example into the `ppuc`
folder of a USB stick: no project, no history. Exporting into a folder that already holds the game
replaces the generated files and the rules and leaves everything else, such as the machine's
`state/`, alone. `File -> Export Game As Zip...` writes the same as a zip archive.

## Disabled devices

A device can be switched off with `enabled: false`. It stays in the project and is left out of
the game folder; so is everything on a board that is switched off.
