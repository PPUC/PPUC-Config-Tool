# Working status

Decisions in force, what works, known gaps. `docs/DESIGN.md` is the design under review; what
changed when, and why, is in the git history.

## Decisions in force (maintainer, 2026-12-01)

- **Only the PPUC package's layout** (maintainer, 2026-12-04): owners of real machines move to
  the new PPUC; older layouts are not supported. Path settings the package's folders imply
  (`model::isObsoleteIniKey`) are never offered or written, and opening or importing a game
  takes them out and says so (`runtime::dropObsoleteIniKeys`). ppuc itself still reads them.

- **Teams are paused** (maintainer, 2026-12-01): it is not settled that ColorizingDMD's team
  projects fit this tool. The work so far (team state in the project file, change packages,
  merges with conflicts, claims, the Team menu, sharing through a folder or GitHub with
  device-flow sign-in, their tests) is kept on the branch `team-feature` and taken out of
  `main`. Taking it up again: merge `team-feature`.

- **Rules are edited as Lua**, with completion and checks (maintainer, 2026-12-01). Rules
  imported from config-tool as Blockly workspaces are edited with blocks again since then (see
  CHANGELOG): the blocks editor makes their Lua, which is only read.
- **config-tool's feature set is the goal, without its separate downloads and exports**
  (maintainer, 2026-12-01): the game folder export replaces them.
- A new project format of our own; default_content_deploy is imported, not kept.
- The project is one zip. Its runtime part is a game folder ppuc-pinmame can run; an export for
  distribution has no project data and no history.
- Commit on `main` until the first release. The repository is `PPUC/PPUC-Config-Tool` on GitHub
  (2026-12-12); pushes only when the maintainer asks.
- **A game is passed on as a table folder** (maintainer, 2026-12-03): Visual Pinball X's folder
  per table, holding the table, its backglass, the PUP and AltSound packs, the music and the PPUC
  game in `ppuc/<name>/`, zipped by `Export -> A table package`. The same folder plays in VPX
  (ppuc's plugin) and on the machine (ppuc-pinmame; its side is a change in `ppuc`). Packs and
  music are not kept in git: a project folder keeps them in its git-ignored `tables/`, one table
  folder per variant, written on every save (`core/project/TableFolder`). ppuc-pinmame runs a
  table folder and its zip since ppuc `a7ce9ff`/`166f2df` (`--game <table folder>`).
- **Others work on the rules in the browser** (maintainer, 2026-12-27): rules from a private git
  repository, the table passed on by the author as a small package (`--without-packs`), both
  played by PPUC/vpinball-web, whose page takes the rules from the checkout
  (`web/ppuc-rules.js`). `File -> Work on Rules Together` (`app/CollaborationWindow`) leads
  through it; the tool runs no git and signs in nowhere. Table files never go into the
  repository or onto the public page.

- **The user interface is reworked for newcomers** (maintainer, 2026-12-04): fields in tiers
  (important, optional, expert; derived from the project; for one run), pages by task instead of
  by file, pages by variant type (ROM conversion or custom Lua game), a start page with a
  checklist. Display keys are the real machine's hardware and belong to the machine; the VPX
  variant is to simulate them later. Diagnostics (Debug*, BenchTest, No*, SwitchMonitor) are
  for one run on the real machine, not part of a project. Done: the tiers of `ppuc.ini`
  (`model/IniTiers.cpp`) and of the schema's fields (`FieldSpec::tier`), `Show all settings`,
  the diagnostics in the Play dialog, `ppuc.ini` on pages by task (`model/IniPages.cpp`) with
  every display below Displays with its Attached box, a variant's Displays page (which DMDs it uses, a virtual DMD, its scoreboard), the colorization as a pack, the library (`runtime/Library`, a view of the assets where they
  are) with previews and a picker in the forms, no page of the file as it is, a variant's pages by its type
  (`model::variantPageTier`), the overview with its checklist (`validate/Checklist`), New
  Project asking which way, the packs' and rules' keys derived from what a variant holds
  (`runtime::derivedIniKeys`), the handbook along the new structure. The proposal's five steps
  are done.
- **An LED may have a lamp number of its own in some variants** (maintainer, 2026-12-16):
  `variantNumber` with the variants it holds in (`numberVariants`), laid over `number` by
  `resolveVariant()` (`runtime::variantNumber()`); for a custom game that lights apart what the
  ROM drives by one lamp. Only LEDs: switches and coils keep the machine's numbers
  (docs/VARIANTS.md, decision 1).

- **The boards on the bus go through ppuc's `ppuc-bus`** (maintainer, 2026-12-20,
  docs/BOARDS.md): the tool does not link libppuc; it drives ppuc-bus with JSON lines, which
  shares the firmware rules with ppuc-pinmame (ppuc `FirmwarePolicy`). The update's allow boxes
  are off whenever the window opens (not taken from ppuc.ini). The bench pulses a coil for its
  maxPulseTime, at most 100 ms (30 ms without one), one coil at a time; ppuc-bus enforces it.

Everything else in `docs/DESIGN.md` waits for review, its open questions in particular.

## What works

- `core/`: the value tree, YAML/JSON/INI, zip with entries copied without unpacking them.
- Components with UUIDs, revisions stamped on save by content hash, references by UUID: boards,
  switches, outputs and their effects, LED strings with their LEDs and effects, switch and lamp
  matrices with their switches and lamps, DIP switches, rules. Switch groups, coil-GI mappings
  and mechs stay fields of the game, as they were in config-tool.
- Board addresses (`model::addressSwitches()`): the ADDRESS DIP switch as io-boards reads it,
  switch 1 the lowest bit and switch 4 not read (`IOBoardController::initializeBoardIdentity()`),
  the same on every board type; so board numbers are 0 to 7, which is also the bus's
  `kMaxBoards`. A higher number on a board that is not virtual is an error of the check. The
  Number field still takes 0 to 255, so that an imported number is shown and reported.
- game.yaml's blocks are kept as they are, with the switches and coils they name as references
  (`runtime::gameBlockReferences()`); lamps stay numbers.
- The runtime part: `io-boards.yaml` (unknown keys kept, disabled devices left out,
  `pollEvents` derived when not set), `game.yaml` and `ppuc.ini` as stored, `rules/*.lua`.
- Import of a game folder, plain or zipped (config-tool's archive layout too), and of
  config-tool's downloads as they are (`.tar.gz`: the game folder or the content), unpacked
  streaming into a temporary folder (`io/TarGz`, `import/Archive`).
- Import of config-tool's default_content_deploy export (`core/import/`): the game is chosen,
  references are followed from it, Drupal UUIDs are kept, the 120 site terms are built in,
  roles become `game.yaml` references, ppuc settings become `ppuc.ini` with the exporter's
  defaults, inlined ROMs, translites, colorizations and music become assets. Checked against
  Flash's archive export (DESIGN §4.5); flash, t2 and tmwrp import.
- The project file: save, open, notice of runtime files edited outside the tool, refusal of a
  newer format; export to a folder or a zip.
- `ppuc-config` (`info`, `import`, `export`, `check`) and `libppuc-check`.
- Round trips of emdemo, Time Warp's exported `io-boards.yaml` and Trinity's `config/` agree with
  the files; libppuc accepts what is generated for the fixture, emdemo and Time Warp.
- Editing: core edit commands with undo (`core/edit/`), the field schema (`model/Schema.h`), the
  checks (`core/validate/`), and a window with a form per component, add and delete from the
  tree, undo and redo, and an Issues panel.
- The tree groups like config-tool's lists (a tester's wish, 2026-12-21): a board's devices
  under folded headings by kind (`Switches`, `Switch Matrices`, `Outputs` of every type, `LED
  Strings`, `Lamp Matrices`), a string's `Effects` and `LEDs` (by position). A heading carries
  its owner's ID and kind, so its menu adds the right part and it keeps its place and fold.
  Under a heading a label drops `kindTitle` in front (`dropKind` in `MainWindow::rebuildTree`);
  one with neither number nor name keeps it; the digits in front are bold (`kBoldPrefixRole`,
  painted by `BoldPrefixDelegate`). `MainWindow::partOrder()` (setting `tree/partOrder`:
  number, the default, or name) sorts a heading's parts, stable; chosen from the toolbar
  (`m_orderButtons`, icons painted with the arrows), the View menu or a heading's menu. LEDs in
  the tree have round swatches (`ColorEdit::swatch(..., round)`).
- LED strings on the PPUC/CPU (`cpuLedStripes`): their `board` names the machine itself (its ID),
  as `rs485.route` names the bus master, so parents, ports, copies and undo work as on a board
  (`model::isOnCpu()`). `kCpuTypeName` gives its pins (GPIO 21 to 24 as ports 1 to 4), but it is not
  among `boardTypes()`. The tree's `PPUC/CPU` is a heading that carries the machine's ID. The
  Virtual Machine does not show these strings: the simulator has only the boards.
- ppuc runs a `.ppuc` directly (ppuc 05971bf, `src/GamePackage.cpp`): unpacked beside it into
  `.<name>.ppuc.game/`, changed entries only, the machine's state kept (DESIGN §7 item 15).
- An LED may mix three lamps (`red`, `green`, `blue` in place of `number` and `color`;
  `core/model/Lamps`). The project keeps the number and the color, the generator leaves them out.
  Everything that asks which lamps an LED has uses `model::lampsOf()`, not its `number`. Lamp
  numbers above 255 stay as they are; libppuc finds them free numbers on the bus, which the
  virtual machine's frames show (not translated back: a known gap). With `mixColors`
  (`model::mixesColors()`) the LED is one lamp on the bus and libppuc sends its color (ppuc
  `docs/PLATFORMS.md`), so the lamp count and the firmware check treat it differently.
- A matrix lamp's position follows its number where a board runs the matrix
  (`core/model/LampMatrix`): WPC, System 3 to 11, Data East, Whitestar, SAM, by the manuals' charts.
  The matrix's `columns` says which end of the board they start at (Hi_8 in its SAM and WPC
  sockets).
  The other platforms' matrices are still to be looked up. Not tried on a machine yet.
- The platforms PinMAME emulates and their fixed numbers are in `core/model/Platforms.cpp`, from the
  VPX scripts. The new game wizard still builds WPC machines only: its solenoid classes, flipper
  windings and opto harness are WPC's.
- The wizard (`core/wizard/`, a port of config-tool's Wizard/*: prompt, parser, platform
  numbers, defaults, hardware allocator, game builder; `app/WizardDialog`). Location page
  corners are the game's `locationCorners`, also read from config-tool's media
  (`field_playfield_corners`); the playfield page maps positions through them.
- config-tool's helpers: `edit::addLedRun` (GiStringForm), `edit::syncSegmentLeds` /
  `withSegmentLeds` (the SegmentLeds hook; applied to every edit in the window and on import),
  `edit::shiftLedPositions` (ShiftAddressableLedStringPositionAction), `edit::reorder`
  (SlideOrderForm), the LED kind count (LedKindSummary).
- Copy and paste (`edit/Clipboard`): parts with their descendants as JSON on the clipboard
  (`application/x-ppuc-config-components`), pasted with new IDs, free numbers and places,
  references among them remapped; duplicating is copy and paste in place.
- Variants (`runtime/Variants`, `docs/VARIANTS.md`, step 1 of 5): `ComponentKind::Variant` holds
  a game's settings keyed as the game's (`ini`, `gameYaml`, `ioBoards` switchGroups,
  coilGiMappings, mechs); DIP switches belong to a variant, rules and board effects name theirs
  (`variants`, none: all). `resolveVariant()` lays a variant over the machine for the generator and
  the checks; `generateRuntimePart()` and friends take the default variant of a game that has
  variants. `ensureVariant()` runs on every import, project open, wizard and new game. The tree
  (step 2) is Machine (page `machine`, its ini, playfield, wiring and media pages, the boards, the
  slides), Variants (pages by engine, `model::variantPages(engine)`, and the start menu card
  `menu`), Rules, Tables. Rules (step 3) have a `role`, effect or
  game (`runtime::ruleRole`, `ruleRunsIn`; a game rule only in a script variant), set on
  opening by `ensureRuleRoles()`, and are under each variant they run in. The export dialog
  (step 4, `project/VariantExport`): `exportVariant`, `exportStartMenu` (a folder per variant,
  `[Menu]` Title and Order filled in), `exportForVpx` (`ppuc/<name>/` and `<table>.ppuc.yaml`).
  Another game as a variant (step 5, `edit/VariantImport`): `importAsVariant()` makes one
  command of its variants, DIP switches, rules and new files, references followed by number;
  `compareMachines()` lists where the wiring differs. All five steps of docs/VARIANTS.md are done.
  A variant's own files are project media under `project/media/variants/<id>/`
  (`runtime::variantFilesPrefix`); `resolveVariant()` places them in its game folder, the save
  writes the default variant's at their place and drops those copies again on opening; imports
  move `isGameFile()` paths there; the media page has a variant mode (`MediaPage(..., variantId)`).
- Several projects in one window (`MainWindow::OpenProject`): a tree root each; the active
  project's game, path and history live in the window's members and are parked in its slot
  when another becomes active. The open project files are kept in QSettings
  (`session/projects`, `session/active`) and reopened by `main()`; the widget tests use their
  own settings domain and leave the session off. Back and forward (`app/NavigationHistory.h`)
  work across projects.
- German user interface (`translations/configtool_de.ts`, `app/Translations`, `Settings` (`app/SettingsDialog`, the theme in `app/Appearance`, after
  ColorizingDMD), the system's language by default) and German handbook (`handbook/de/`, shown in
  the interface's language, English where a chapter is missing). The core's texts (issues, undo
  labels, import, open and save messages, the wizard's errors and notes) are kept in English and
  as `text::Message` (`core/text/Message.h`: an English pattern with %1 to %9 and its
  arguments), which the window translates in the context `ppucconfig::core`; the CLI and the
  core's tests see the English. Left English: the `ppuc.ini` descriptions, `wiring.md`, and
  what comes from below the core (zip and file errors, yaml-cpp's and Lua's own messages).
- The handbook in the window (`app/HandbookWindow`, `Help -> Handbook`, F1 at the chapter of
  what is shown): `handbook/en/*.md` built in as resources, links between chapters, search.
- Project media (`model::kProjectMediaFolder`, `project/media/`): assets saved in the project
  file and left out of every export; manuals and location pictures from config-tool. The
  playfield page (`app/PlayfieldPage`) places devices (`playfield` {x, y}, authoring).
- Playfield from a VPX table (`vpx/TableImport`, `app/VpxTableImport`): VPX's `-Convert` unpacks
  the table, the script and the parts' names give the numbers, the dialog takes the positions
  ticked and the picture as the machine's (`playfield/playfield.png`, a game folder file) or a
  variant's own. With a playfield picture the generator writes `playfield/playfield.yaml` for
  ppuc's tests.
- AltSound and PUP packs (`runtime/Packs`, config-tool's extractReferencedArchives() rules):
  from a zip on disk as assets read on save, from config-tool's content unpacked into memory;
  `Settings -> Media`.
- Pack editors (`app/PackEditor`, `runtime/PupPack`, `runtime/AltSoundPack`, `io/Csv`), for
  what PPUC's ROM-less games need: a PUP pack's `screens.pup`, `playlists.pup` and
  `triggers.pup`, and an AltSound pack's `altsound.csv` with PPUC libaltsound's optional columns.
  Read as VPX's PUP plugin and libaltsound read them; unchanged lines, unknown columns and the
  pack's other files are kept byte for byte. A dialog from the Media page: one undo step per
  editing. G-Sound (`g-sound.csv`) and legacy AltSound packs, PUP's PlaySSF/CustomFunc
  parameters, labels and DMD capture are not edited (no PPUC game uses them).
- PUP packs converted for a machine (`runtime/PupConvert`, `app/PupConvertDialog`, `ppuc-config
  pup-convert`, 2026-12-21): for dmd-zedmdos on a Raspberry Pi 4 or 5, which both decode only HEVC
  in hardware (the Pi 5 has no H.264 decoder). Every video a shown screen plays is encoded at the
  pixel size it is shown at, on several screens the largest one's (HEVC Main 4:2:0, BT.709, at most 30 fps, a keyframe a second, AAC at
  48 kHz); screens the machine does not show are switched off and their files left out. Since
  2026-12-27 also for a Pi 3 or Zero 2 W (`PupCodec::H264`, the machine's field `pupCodec`): H.264
  High, level 4.1, at most 1080p's macroblocks, two reference frames; not run on one of these Pis
  yet. The overlay of each window can be chosen (`runtime/PupOverlay`, 2026-12-27): the `D0`
  trigger that plays from `PuPOverlays` or `PuPAlphas` on the window's own screen is changed in the
  converted pack; overlays a pack changes by other triggers during the game, and the stick export
  of a project, keep the pack's.
  Which screen plays a file is what the triggers and `screens.pup` say; PUP ignores the screen
  `playlists.pup` names, so it only counts for a playlist nothing plays. The dialog lists every
  video with codec and size before and after, and checks it off (2027-01-01).
  Screens are placed as VPX's PUP plugin places them. Runs an external ffmpeg with libx265
  (`io/Process`, no shell); the packages do not bring one yet. The USB stick export converts a
  project's packs when the machine's monitors name PUP windows (the monitor's `pup` key,
  Backglass/ScoreView/Topper); the zip, folder and table exports do not (they are for other
  machines and for VPX on a PC). A stick exported raw before keeps the raw files of windows the
  conversion leaves out.
- Downloaded PUP packs (`runtime/PupPackSource`, 2026-12-21): a zip or its folder as PinUP
  packs are distributed. The pack folder with the most media is taken, `PuPCapture` added from
  a sibling, and the layout options of `PuP-Pack_Options/` applied as their batch files would.
  The batch files are only read: plain `copy`/`xcopy` from the option's folder into the pack is
  understood, every other line is listed and not done; a pack whose scripts do more needs a look
  by hand. Full screen (`PupLayout::fullscreen`) moves the main screens to the whole window and
  switches the frame's screens off; that is a guess at what the pack's frame is (the largest
  screen and those at its place), shown in the dialog's picture before converting. Whether
  odd-sized HEVC (1720x736 and the like) decodes as fast as 16-aligned sizes on the Pis is not
  measured.
- Kit add-ons (`project/KitAddons`, 2026-12-13): Lua on ppuc's game kit that a game carries in
  `addons/<name>/` with its `addon.yaml` (ppuc ships the kit alone; add-ons come from PPUC's
  `lua/addons/` or from others). Kept once as project media (`project/media/addons/<name>/`),
  used by the variants that name them (`gameYaml.kitAddons`), copied into their game folders by
  `runtime::resolveVariant`. A custom game's page adds, updates and removes them (one undo step
  each), `ppuc-config addon` does the same; the check reports a named add-on the project lacks.
- Effects: named modes (`FieldSpec::named`, libppuc's ResolveLedEffectMode and
  ResolvePwmEffectMode), LED effect colors (`FieldType::ColorList`), gamma, fade rate, size,
  `simpleTrigger` as dotted fields, string segments (`FieldType::RangeList`, by number, as the
  firmware's setSegment() takes them); checks for colors, partial triggers and segments.
- `wiring.md` (`runtime::wiringDocument()`, a port of config-tool's `WiringDocument`) from the
  generated io-boards document and the devices' cable colors; `File -> Wiring`, `ppuc-config
  wiring`. Matrix line geometry is config-tool's for IO_16x8_matrix, IO_16_8_1 and Out_8x10.
- Slides (`ComponentKind::Slide`, `app/SlideEditor`): fields, picture, markers on a canvas;
  `runtime::slidesDocument()` writes `slides/slides.yaml` with the music credit slides as
  config-tool's `musicAttributionSlides()`; imported from `slides.yaml` (credits recognised and
  left to the generator) and from config-tool's slide nodes.
- Media (`app/MediaPage`, `Settings -> Media`): translites with a preview, music with titles
  and credits (the game's field `music`, generated as `music/tracks.yaml`), other files; file
  changes are edit commands (`edit::setAsset`).
- Tables per kind (`app/TableEditor`) with bulk edits (`edit::setFieldOfAll`, `renumber`,
  `duplicateComponents`, several deletes as one step); the form's field widgets shared with
  them (`app/FieldWidgets`); a color picker (`app/ColorEdit`).
- The rules editor (`app/LuaEditor`): highlighting, completion, handler skeletons, hints, and the
  rule checks (`core/validate/LuaCheck`): compiled with Lua 5.5.1 (ppuc's `LUA_VERSION`, not
  run), unknown `ppuc.*` functions and handlers, literal device numbers the game lacks. ppuc's
  Lua API is a table in `core/model/LuaApi.cpp`; a test compares its names with ppuc's
  registrations.
- Rules on the Playfield (`app/RulesPlayfieldWindow`, `Run -> Rules on the Playfield...`,
  2026-12-27): a script variant's modes and shots, the chosen mode run in ppuc's offline simulator
  (`core/sim/RulesPreview`, `libs/ppuc-lua/sim.lua` a copy the tests compare with ppuc's), its
  lamps on the playfield, its Lua beside it. The rules run with ppuc's four libraries only, with a
  limit on time and memory. Checked with Dirty Harry's two script variants. Not there: making
  shots, GI strings, balls (Visual Pinball X with the PPUC plugin plays the rules).
- The Virtual Machine (`app/VirtualMachineWindow`, `Run -> Virtual Machine...`, 2026-12-20):
  the machine on io-boards' board simulator with ppuc-pinmame on it, bench test, Lua game or ROM;
  three tabs of one state (`core/sim/MachineState`): playfield, wiring diagram, timeline. The
  tabs follow the chosen variant (`runtime::resolveVariant()`). The timeline is a logic
  analyser's: the state keeps every change of every switch, output, lamp and LED of the run
  (`channels()`, up to 2 million changes, then the older half goes), drawn as tracks by board,
  zoomed from a microsecond to the whole run, with the cause links over it. Run findings in
  Issues; a refused setting named, damaged frames and bus collisions apart from it (io-boards
  fcc7e95 reports `frameDamaged`; an older simulator says `configRefused` for them). Every run
  writes a log folder under the application data's `logs/virtual-machine/`, the newest 20
  kept. Checked end to end with Dirty Harry (bench coil
  test fires coils, a Lua game and the ROM drive the LEDs at about 92 to 113 frames a second);
  the widget test `testVirtualMachineRun` repeats that where the programs are given
  (`PPUC_CONFIG_VM_*`), CI skips it.

- The Boards window (`app/BoardsWindow`, `Run -> Boards...`, 2026-12-20, docs/BOARDS.md): a
  serial port or the board simulator; scan with type, firmware, build, last start, gate and
  counters, diagnostics; firmware plan and update from ppuc's folder or one `.uf2` with the
  three allow boxes, progress, the version after the restart; a bench (switches live, coil
  pulses, lamps, lamp colours, GI); the boards against the project's (`bus::compareBoards()`,
  in Issues while connected). `app/BusSession` is the only code that talks to the bus.
  `ppuc_config_boards_tests` runs it all on the simulator (`PPUC_CONFIG_BUS`, `PPUC_IO_SIM`).
  The Virtual Machine's bench runs on the same ppuc-bus (by hand, coil test, lamp test; a click
  pulses a coil or switches a lamp); ppuc-pinmame's own bench tests stay in Run -> Play.
  Its Wiring tab lights LED chains in their colours, pins and data lines, and flashes what
  changed; the host is named as what runs (ppuc-bus or ppuc-pinmame).
  The timeline has bus lanes from the simulator's `frame` events (`sim::Frame`,
  `sim::summarizeBus()`, `framesCsv`/`framesJson`), a time cursor the playfield and wiring follow
  (`LiveMap::isActiveAt()`/`ledColorAt()` from the trace), a window of time for the bus, and the
  bench tests' pause.
  `sim::describeFrame()` (core/sim/FrameDecode) reads a frame in words with the project's names
  (English, like the protocol's names); ppuc-bus's configuration failing is a finding.

## Interim, to be replaced

- **ppuc.ini** is stored as read, or as config-tool's exporter wrote it (every key, its defaults);
  the importer keeps its own copy of the exporter's keys and defaults.
- **The tutorial's part on the real board** (`handbook/en/17-hello-world.md`) is written from the
  IO_16_8_1's KiCad files and README and checked on the board simulator only; nobody has followed
  it on hardware yet. Its trough that is not connected is there because ppuc refuses an `emGame`
  block without a start switch, a trough and its coil.
- **Editing gaps.** Keys ppuc may add later are shown under Other fields or kept unseen. The labels of
  `game.yaml` keys and the `ppuc.ini` descriptions are English.
- **ppuc.ini keys** come from ppuc's reference (`examples/ppuc-pinmame.ini`) through
  `tools/generate-ini-keys.py`. It lists every key ppuc reads (ppuc 025a7cb), so the
  generator's SUPPLEMENT is empty; a key ppuc reads but does not document goes there until
  it does.
- **Assets** of a zipped game folder below a folder of the zip are unpacked into memory when
  saved; copying them as they are needs the entry renamed in miniz.
- **Virtual Machine: cause and effect through the game is a guess.** An output that goes on
  within 250 ms of a switch is shown as probably caused by it; the simulator does not see the
  game. A bench test's coil can be linked to a switch pressed just before. Fast switches and
  pulse ends are exact (the board's wiring and the simulator's order).
- **Virtual Machine: no balls.** The trough's switches start open, so a ROM or Lua game cannot
  start a game by itself; slingshots and jets fire only in a game, as in the machine. Holding
  the trough switches gives it balls.
- **Virtual Machine needs a ppuc-pinmame with libppuc 538bfdf or later** (the simulator's
  transport); ppuc 2996aa6 pins libppuc 01b0ae8, which has it.
- **The Boards window needs ppuc 7f0a7ab or later** (ppuc-bus, beside ppuc-pinmame); until
  ppuc is built with it, set `run/busTool` to a ppuc-bus by hand. Hardware checks waiting at the
  cabinet: docs/BOARDS.md, section 5.
- **libppuc-check** builds against whatever `../libppuc` holds; the tool will pin libppuc by SHA
  once it has a `platforms/` of its own.

## Not started

- Teams (paused, see above).
- Further languages (English and German now), icons.
- **CI** (`.github/workflows/config-tool.yml`) builds, tests and packages all four platforms
  since 1fdddff (2026-12-13): a Windows zip, Linux x86_64 and aarch64 AppImages, a macOS zip.
  Only the macOS package was ever started; whether the Windows and Linux ones start, and
  whether windeployqt and linuxdeploy-plugin-qt ship the multimedia backends (FFmpeg on Windows
  and macOS, GStreamer with Ubuntu's Qt 6.4), is unchecked. With Qt 6.4 (the Linux packages)
  the handbook PDF's links to headings go nowhere: that Qt writes no link targets.
  CI does not run `libppuc-check` or the workspace round trips yet: they need libppuc, ppuc and
  ppuc_games at pinned, pushed commits beside the checkout.
