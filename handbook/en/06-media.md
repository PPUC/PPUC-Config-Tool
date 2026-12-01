# Media

`Settings -> Media` holds the files of the game folder the tool does not write itself. Every
change here is one step for `Edit -> Undo` and goes into the project file when it is saved.

## Translite

Two images, side by side, with a preview:

- **In the game** is `translite-on.<ext>`, shown while a game is played.
- **Attract mode** is `translite-off.<ext>`, shown between games.

`Choose...` (or `Replace...`) takes an image (PNG, JPEG, BMP, WebP). The tool names it as ppuc
looks for it; a translite under another name ppuc would take instead (`translite.png`,
`translite-attract.png`) is replaced. `Remove` takes it out of the game.

## Music

The game's music, played by ppuc's music player, and the **title** and **credit** its song
chooser shows. They are written as `music/tracks.yaml`.

- `Add...` adds audio files to `music/`, titled after their file names.
- Edit a title in its cell. Double-click a credit to edit it: it may run over several lines,
  as a track's license asks for it ("Music track: ... by ...", "Source: ...").
- `Remove` takes the selected tracks out, with their titles.
- `Listen` (or a double-click on the file) opens the track in the system's player.

A title whose file is missing is shown in red: remove it, or add the file again. A game
imported from config-tool keeps the titles and credits config-tool had.

## Other files

Everything else of the game folder: the ROM (`pinmame/roms/`), colorizations
(`pinmame/altcolor/<rom>/`), AltSound packs. `Add...` asks for the file, then for the
folder it goes in. `Remove` takes the selected files out, `Save As...` saves one where you
choose. Slide pictures are chosen on their slides (see [Slides](07-slides.md)). The generated
files (`io-boards.yaml`, `game.yaml`, `ppuc.ini`, `rules/`, `music/tracks.yaml`,
`slides/slides.yaml`) are not files here: they are written from the project.
