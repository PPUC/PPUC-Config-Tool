# PPUC Config Tool – Changelog

The changelog follows the git tags. A section takes a version number when that version is
tagged; the changes since the last tag are listed under *Next version*.

## Next version

- The project file `.ppuc`: a zip holding the game folder `ppuc-pinmame` runs and, beside it, the
  project (one entry per board, switch, output, LED string and rule, each with an ID for life and
  a revision).
- Import of a game folder (`io-boards.yaml`, `game.yaml`, `ppuc.ini`, `rules/`, assets), plain or
  zipped.
- Export of the game folder alone, to a folder or a zip, without the project.
- `ppuc-config`: `info`, `import`, `export`, and `check`, which runs libppuc's own validator on
  the generated `io-boards.yaml`.
- LEDs, effects, switch and lamp matrices and DIP switches are components of their own; the
  switches and coils `game.yaml` names follow when they are renumbered.
- Import from config-tool's content export (`File -> Import From config-tool Content...`,
  `ppuc-config import <content folder> <new.ppuc> --game <title>`): boards, devices, LEDs,
  effects, matrices, DIP switches, rules, ppuc settings and the ROM, translites, colorization and
  music; what is not carried over is listed.
- The editor window: the game's boards with their devices, and the rules; fields edited as text.
