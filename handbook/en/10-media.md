# Media

`Machine -> Media` holds the files of the game folder the tool does not write itself. Every
change here is one step for `Edit -> Undo` and goes into the project file when it is saved.

## A variant's own files

Every variant has a `Media` page too, for its own files: its ROM, its AltSound and PUP packs, its
colorization, its backglass, a custom game's scoreboard, or a translite of its own. They go into
that variant's game folder only, and take the place of the machine's file of the same name there;
the machine's files are in every variant's. Music and documents are the machine's.

An import puts the game's own files (everything under `pinmame/`, `pup/` and `scoreboard/`, and a
`.directb2s`) on its variant, the rest on the machine. Projects from before keep their files on the
machine, where every variant has them.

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

## Sound, video and color packs

An **AltSound** pack (the ROM's sounds replaced), a **colorization** (Serum's `.cRZ`, or VNI/PAL:
the ROM's DMD in color) and a **PUP** pack (videos for PinUP Player) come as zip archives, or as
folders where Visual Pinball X keeps them. `Add AltSound Pack...`, `Add Colorization...` and
`Add PUP Pack...` take the zip (`From a Zip...`) or the pack's folder (`From a Folder...`) and
put its files where config-tool put them:

- an AltSound pack into `pinmame/altsound/<rom>/` (the ROM is `[Game] Rom` of `ppuc.ini`); a
  pack that wraps everything in one folder is unwrapped;
- a colorization into `pinmame/altcolor/<rom>/`, unwrapped the same way; it turns `AltColor` on
  ([Games](07-games.md), Packs and Rules);
- a PUP pack into `pup/pupvideos/<its folder>/`, the folder name the pack brings (PUP looks the
  pack up by it), or `pup/pupvideos/<rom>/` when it brings none.

A pack replaces the one in its folder. macOS's `__MACOSX` and `.DS_Store` are left out, and a
zip with an entry pointing outside its folder is refused whole. The files are read from the zip
or the folder when the project is saved, not before: packs run to gigabytes. Keep them until you
have saved. `Remove` takes the selected pack out.

A project folder keeps the packs, the music and the table out of its own files, in its table
folders (see [Project Files](02-project-files.md)), so that a repository does not hold them. A
pack folder can also be copied into the variant's table folder by hand; the next opening finds
it.

A game imported from config-tool brings its packs along, unpacked the same way.

## Other files

Everything else of the game folder: the ROM (`pinmame/roms/`), colorizations
(`pinmame/altcolor/<rom>/`). `Add...` asks for the file, then for the
folder it goes in. `Remove` takes the selected files out, `Save As...` saves one where you
choose. Slide pictures are chosen on their slides (see [Slides](11-slides.md)). The generated
files (`io-boards.yaml`, `game.yaml`, `ppuc.ini`, `rules/`, `music/tracks.yaml`,
`slides/slides.yaml`) are not files here: they are written from the project.
