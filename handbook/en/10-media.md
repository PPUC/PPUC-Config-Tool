# Media

A variant's `Media` page holds the files of its game folder the tool does not write itself: the
translites, the music, the packs and the rest. `Machine -> Shared Files` holds the files every
variant takes. Every change here is one step for `Edit -> Undo` and goes into the project file
when it is saved.

## The library

`Library`, last in the tree, lists every file of the project once: ROMs, AltSound and PUP packs,
colorizations, scoreboards, backglasses, tables, pictures, videos, sounds, music and documents.
A pack or a scoreboard is one entry for its folder. Choose a type or search by name; the grid
shows pictures as thumbnails. The side shows the chosen one: a picture large, a PDF (a scanned
manual) page by page, a video or a sound played in place (`Play`, `Stop`), a pack's files, each of them to preview, and who uses it
("Translite of Trinity", "Picture of the slides How to play"). `Go There`, or a double-click,
opens the page where it is used.

A picture or a PDF zooms, for reading a scanned page: Cmd/Ctrl with the mouse wheel, or a pinch,
and `+`, `−` and `Fit` below the preview. A zoomed picture moves with the wheel or a drag; a PDF
scrolls. A build without Qt PDF opens a PDF in the system's viewer instead.

The forms choose from the library: a translite's `Choose...`, a slide's and the playfield's
`Add Picture...`, `Choose...` beside a start menu card's `Image` and `SelectedImage`, `From the
Library...` in the music and in each pack's menu. A card's picture that is a file of the game's
folder is named as it is; any other is copied into the variant's `menu/`. The picker shows only what the form
takes, with the same preview; `From a File...` takes a file from the disk instead. A file used
from the library for another game or another place is that game's as well: the same file, put
where that game looks for it.

## Shared and own files

Two games of one machine rarely want the same media. The original ROM shows the original
translite; a custom game shows its own art, plays its own music, or none.

- **Shared files** are the machine's, on `Machine -> Shared Files`. Every variant takes them into
  its game folder.
- **Own files** are a variant's, on its `Media` page: its ROM, its packs, its backglass, a
  custom game's scoreboard, its translites and music. They go into that variant's game folder
  only, and take the place of a shared file by the same name.
- **Leaving a shared file out:** a variant's page lists the shared files it takes beside its own,
  marked `(shared)`. `Remove` on a shared file leaves it out of this variant only; the machine
  and the other variants keep it. `Shared Files Left Out` lists them, and `Take Again` brings
  one back.

So one copy of a file serves every game that wants it, and a game that does not want it leaves it
out, without a copy for each game. Documents are on `Manual and Sources`
([Machine](04-machine.md)).

An import puts the game's own files (everything under `pinmame/`, `pup/` and `scoreboard/`, and a
`.directb2s`) on its variant, the rest on the machine as shared files. Projects from before keep
their files on the machine, where every variant takes them until it leaves one out.

## Translite

Two images, side by side, with a preview:

- **In the game** is `translite-on.<ext>`, shown while a game is played.
- **Attract mode** is `translite-off.<ext>`, shown between games.

`Choose...` (or `Replace...`) takes an image (PNG, JPEG, BMP, WebP). The tool names it as ppuc
looks for it; a translite under another name ppuc would take instead (`translite.png`,
`translite-attract.png`) is replaced. `Remove` takes it out of the game; a shared translite is
left out of this variant only.

## Music

The game's music, played by ppuc's music player, and the **title** and **credit** its song
chooser shows. They are written as `music/tracks.yaml`. The list is the variant's: each game has
its own, and plays every file of its `music/` folder, so a shared track a game should not play is
left out with `Remove`.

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

## Editing PUP and AltSound packs

A PPUC game without a ROM brings its own videos and sounds: the rules fire a PUP trigger with
`ppuc.pupTrigger("D", n, 1)` and send a sound command with `ppuc.soundCommand(id)`. The two
editors cover what such a game needs of its packs, and nothing more.

- **Open one:** choose a PUP or AltSound pack under `Sound, Video and Color Packs` and click
  `Edit...`, or double-click it.
- **Start one:** `Empty Pack...` in the menu of `Add PUP Pack...` or `Add AltSound Pack...`. A
  PUP pack asks for its folder name, the ROM's by default, since PUP looks the pack up by it; an
  AltSound pack goes under the ROM.
- **Apply:** `OK` puts every change of the editor into the project as one step, which `Edit ->
  Undo` takes back. `Cancel` changes nothing.
- **What stays:** a line you do not change is written as it was, with its quotes, its line
  endings and its encoding. Columns the editor does not show are kept, and so is every other file
  of the pack (videos, samples, `altsound.ini`, `loops.json`).
- **Problems:** below the table, the editor lists what VPX would leave out: a playlist without
  its folder, a file a playlist lacks, a sample the pack lacks. Their rows are marked. A
  double-click on a problem shows its row.

A field cannot hold a `"`: neither PUP nor AltSound can read one. AltSound also splits a line at
every comma, so a comma in an AltSound field becomes a blank.

### PUP pack

Three tabs, one per file of the pack:

- **Triggers** (`triggers.pup`): what plays when.
  - `Trigger`: `D<n>` for `ppuc.pupTrigger("D", n, 1)` of the rules; `D0` plays when the pack
    starts.
  - `Screen`, `Playlist` and `File`: where it plays, and what. No file plays the playlist's next.
  - `Action`: how it plays. `Loop` repeats it until another trigger plays; `Normal` plays it
    once.
  - `Priority`: a trigger plays over one of a lower priority.
  - `Add` takes the next ID and the next `D` number; `Duplicate` copies the selected triggers
    with new numbers. `Play` opens the trigger's file in the system's player.
- **Playlists** (`playlists.pup`): one per folder of the pack. `Random` plays its files in a
  random order. `Add Videos...` copies videos or pictures into the selected playlist's folder.
- **Screens** (`screens.pup`): screen 2 is VPX's Backglass window. `Position` puts a screen on
  another one, as `<screen>,<x>,<y>,<width>,<height>` in percent of that screen; Trinity places
  its scenes into the scoreboard's window this way.

`Search` above the triggers shows only the rows with the text.

### Converting a PUP pack for a machine

A Raspberry Pi 5 decodes only HEVC videos in hardware, a Pi 3 and a Zero 2 W only H.264, a Pi 4
both. `Tools > Convert PUP Pack for a Machine...` converts any PUP pack, a downloaded one for a ROM
machine as well as a game's own, so that the machine's Pi plays every video in hardware. It needs
no project open.

- **PUP pack:** the pack's folder, the one with `screens.pup`, or the zip as it is downloaded
  (`Zip...`), or the folder it was unpacked into.
- **Layout option:** for a download with options. Many packs come with
  `PuP-Pack_Options/<option>/` and a Windows batch file for each, which copies that option's
  `.pup` files over the pack's own: `DMD on BG`, `Topper on BG`, `BG and Topper separate` and
  the like. The dialog reads the batch files, never runs them, and offers the options, each with
  the windows it needs. What a batch file does beyond copying from its option's folder is listed
  under the pack and not done.
- **Name (ROM):** the name the converted pack goes by. ppuc-dmd finds a pack by the ROM it runs:
  `[Game] Rom` in `ppuc-dmd.ini`, or the folder of the Serum colorization. A download is often
  named after another ROM (Pinball Arcade's `spagb_100` for Ghostbusters, say); the dialog
  suggests the pack's folder name without a `b2s` ending.
- **Converted pack:** a folder of its own, named like the pack; on the machine it goes to
  `pupvideos/<name>`. A folder chosen to hold packs gets one with the name in it.
- **Machine's Pi:** which codec the videos get.
  - `Raspberry Pi 4 or 5 (HEVC)`: the same pack runs on both.
  - `Raspberry Pi 3 or Zero 2 W (H.264)`: at most 1920x1080. For a larger monitor the videos
    are encoded smaller, in the same shape, and the Pi scales them up. These two Pis are much
    weaker: choose few windows, and rather 1280x720 than 1920x1080 on a Zero 2 W.
- **Windows of the machine:** which of PUP's windows the machine shows, and the size of its
  monitor. `Backglass` is PUP's screen 2 (or 6), `Score view (FullDMD)` screen 5 (or 1),
  `Topper` screen 0, each with every screen placed in it.

  In an option `Topper on BG` the box at the bottom of the backglass is the topper (`0
  Topper`). An option `DMD on BG` leaves a grey place there for the DMD a PC shows on the
  backglass; on a machine with a real DMD it stays background.
- **Overlay**, the last box in a window's row: the picture PUP lays over the whole window, with
  holes where the videos show. Packs often bring several, and one is on from the start.
  - `The pack's: ...` leaves it as the pack has it.
  - Another picture of the pack takes its place, `No overlay` switches it off.
  - `Own picture...` takes a PNG of yours with transparent places. It is stretched over the
    window, so make it in the window's size, 1920x1080 for a monitor of that size. The converted
    pack gets a copy; the pack you converted from stays as it is.

  The picture below shows the overlay in its place, and the text how much of each screen it
  hides. Dark overlays look better on a monitor behind glass than bright ones.
- **Main videos full screen, without the pack's frame:** many packs draw a frame around their
  videos, with small screens in it. A backbox often has a frame of its own around a monitor
  smaller than the backglass. Then the main videos (the largest screen in the window, and those
  at the same place) fill the whole window, the frame's small screens are switched off, and the
  window's own screen stays behind. The pack's overlay goes too, unless you choose one. `Fill, cut at the edges` fills the window and cuts what
  sticks out; `Fit, black bars` shows the whole video. A topper an option places inside the
  backglass is one of the frame's screens and goes as well: choose an option without it.
- **DMD triggers:** who fires the pack's `D` triggers on a PPUC/DMD machine (`[PUP] Triggers` in
  `ppuc-dmd.ini`). `Automatic` takes the Serum colorization's PUP triggers when it has any,
  else the pack's own DMD images (`PuPCapture`). A colorization with PUP triggers was made for
  one pack: for another pack choose `The pack's DMD images`, and Serum only colorizes.
- **Sound:** `Play the pack's sound` switched off shows the videos silent (`Sound = 0` under `[PUP]`
  in `ppuc-dmd.ini`), for packs whose sound the machine does not need. The machine then does not
  decode the sound at all; an AltSound pack is still heard. The converted pack keeps it, so the line is all there is to change.

Below the windows the dialog shows what that means for the pack before anything happens: a
picture of the windows with each screen in it by its number and its name from `screens.pup`
(grey the window's own screen, the background or frame; orange the screens placed in it; blue
the main videos full screen), each screen with its size in pixels, the screens switched off, and how many videos are converted.

What the download needs besides is done on the way:

- **The pack with the media** is taken when the download has several pack folders (a PinUP pack
  often has one with only the `.pup` files and `PuPCapture` and one with everything, ending in
  `b2s`).
- **`PuPCapture`**, the DMD images the triggers match, comes from the sibling folder when the
  pack with the media lacks it, and is always kept, whatever screen the pack lists it under.
- **Batch files, the option folders and the readme** stay out of the converted pack. `Readme...`
  shows the readme; its Windows steps are not needed.

The tab `Videos` lists the videos one by one:

- **Before converting:** the codec and size each video gets, and the PUP screens that play it.
- **While converting:** the dialog changes to this tab and checks off each video as it is done,
  with the codec, picture size and file size of the original and of the converted one.
- **`State`** says what happened: `converted`, `copied` (it was right already, or has
  transparency), `unchanged` since the last run, or `failed` with ffmpeg's reason.

After converting, the progress bar says `Done`, `Close` is the button Return presses, and
`Convert Again` converts into the same folder once more (only what changed). The dialog says
where the folder goes on a PPUC/DMD machine
(`pup/pupvideos/<name>` on the SD card's boot partition) and the lines `ppuc-dmd.ini` needs.

- **Each video** is converted at exactly the size it is shown at; a video placed in half
  of the backglass gets half of its pixels. One that plays on several screens gets the largest
  one's size.
- **What the machine does not show** is left out and not converted: a topper's videos when there
  is no topper. Its screens are switched `Off` in the converted `screens.pup`.
- **Videos with transparency** are copied as they are and listed: neither codec has any here, so
  the Pi decodes them in software.
- **Again into the same folder** converts only what changed, and removes what a window switched
  off no longer needs. The folder remembers its windows, overlays and its Pi (`ppuc-screens.ini`):
  choosing it again brings them back. For another Pi every video is converted again.

A project does this by itself: when the machine's monitors say which PUP window each shows
(`Monitors` under `Displays`, column `PUP window`), `Export To USB Stick...` converts the game's
PUP packs for them, with a progress window and `Cancel`; exporting to the same stick again
converts only what changed. `PUP videos for` below the monitors says which Pi the machine has.
Without PUP windows on the monitors the packs are copied as they
are.

The conversion needs `ffmpeg` with libx265 for HEVC and libx264 for H.264 (Homebrew's has both):
`Settings > Run > ffmpeg`, else the one on the PATH. Converting takes a while; `Cancel` stops
after the current video, and converting again goes on there. On the command line: `ppuc-config
pup-convert <pack> <converted folder> --backglass 1920x1080 --topper off`, with `--codec h264` for
a Pi 3 or Zero 2 W; a downloaded zip takes `--option N` (a run without lists the options), and
`--fullscreen fill` or `--fullscreen fit` shows the main videos full screen, and `--overlay` takes
one of the pack's overlays (a run with `--dry-run` lists them), a PNG of yours or `none`.

### AltSound pack

One table, `altsound.csv`: a row per sound command (`ID`, hex) and the sample it plays. Several
rows with the same ID are one sound, and AltSound plays one of their samples at random.

- `Channel`: music (0) plays one at a time; a jingle (1) pauses or ducks the music; a sound
  effect (-1) plays over everything.
- `Gain` is the sample's volume, `Duck` the music's while it plays (below 0: the music pauses).
  `Loop` and `Stop` are boxes.
- `PPUC's Columns` shows the columns PPUC's libaltsound reads after the classic ones: groups,
  stops, loop points and ducking ramps. Other AltSound players leave them out. A value in a
  column the file does not have yet adds that column.
- `Add Samples...` copies sound files into `samples/`, with a row each. They take the IDs from
  0x1000 up that the pack does not use yet: a game's own sounds, which no ROM sends.
- `Play` opens the row's sample in the system's player.

The editor opens AltSound packs with an `altsound.csv`. G-Sound packs (`g-sound.csv`) and legacy
packs are shown, but not edited.

## Other files

Everything else of the game folder: the ROM (`pinmame/roms/`), colorizations
(`pinmame/altcolor/<rom>/`). On `Machine -> Shared Files` the list has every shared file, the
translites and the music among them. `Add...` asks for the file, then for the
folder it goes in. `Remove` takes the selected files out, `Save As...` saves one where you
choose. Slide pictures are chosen on their slides (see [Slides](11-slides.md)). The generated
files (`io-boards.yaml`, `game.yaml`, `ppuc.ini`, `rules/`, `music/tracks.yaml`,
`slides/slides.yaml`) are not files here: they are written from the project.
