# PPUC Config Tool – Changelog

The changelog follows the git tags. A section takes a version number when that version is
tagged; the changes since the last tag are listed under *Next version*.

## Next version

- **PUP packs without their sound:** the setting `PUPSound` of `ppuc.ini`, on the page of the packs.
  Needs a ppuc from the same day or later.
- *Convert PUP Pack for a Machine* gives a video the size of the screens that play it. In a pack
  whose `playlists.pup` names the topper for every playlist, videos of other screens got the
  topper's size. A new run into the same folder encodes only the videos whose size changes.
- *Convert PUP Pack for a Machine* lists the videos: codec and size each gets, and the screens that
  play it. Converting checks them off one by one, with the original beside the result.
  `ppuc-config pup-convert` prints each video's original.
- The lines the converter gives for a pack without its sound are now `Sound = 0` under `[PUP]` in
  `ppuc-dmd.ini`. It needs a ppuc-dmd from the same day or later; an older one takes
  `[Sound] Enabled = 0`, which a newer one reads as no sound at all, AltSound included.
- The handbook has a tutorial, *Hello World With One Board*: from an empty project to a push button
  that lights an LED by a rule in Lua, first on the simulated board, then on a real IO_16_8_1 with
  its firmware, jumpers and wiring. The finished project is in `examples/hello-world`.
- **GI on ordinary outputs:** an output of the new type `gi` follows a GI string, its number. For GI
  made of bulbs or a plain strip, as behind a Stern SAM's one relay; several outputs may follow one
  string. Needs a ppuc from the same day or later: an older one takes the output for a coil.
- **A flipper with one winding and hold power** (Stern SAM) no longer needs a maximum pulse of 1 to
  40 ms. With that or with an end-of-stroke switch as its stop switch it drops with the button
  held, and a warning says so now. A power winding with a hold winding beside it is checked as
  before.
- **A lamp of a lamp matrix takes its position from its number** where an Out_8x10 runs the matrix:
  a new lamp, a changed number or row count, `Renumber`. A Stern SAM and a Whitestar count along the
  rows, Williams, Bally WPC and Data East along the columns. The matrix's new field `Columns` says
  whether the first column is on Hi_1 or Hi_8, where the board's sockets for a Stern SAM's and a
  WPC's connector have it; the lamps follow. A position of your own stays. A lamp matrix has a
  button `Positions From the Numbers` for the lamps it holds already, and a warning says when some
  are elsewhere.
- *Convert PUP Pack for a Machine* chooses the overlay of each window, the picture with holes a pack
  lays over its videos: the pack's own, another one it brings, none, or a PNG of your own. The
  preview shows it, and how much of each screen it hides. Full screen leaves the pack's overlay
  out. `ppuc-config pup-convert` takes `--overlay`, `--scoreview-overlay` and `--topper-overlay`.
- `Run -> Rules on the Playfield...` shows a custom game's modes on the playfield: a mode chosen in
  the list runs in ppuc's simulator, and the playfield shows the lamps it lights, in their colors,
  and the switches of the shots it waits for. Beside it are its texts, values and Lua. It follows
  every change of the rules. Needs PPUC's game kit beside ppuc-pinmame.
- The hint on a switch's number has more and corrected cabinet switches: a Stern MPU-100's coins and
  slam tilt, a Gottlieb System 3's start button, a Bally 6803's self test and keypad, and the ones
  of Apollo 13, GoldenEye and Breakshot, which differ from their platform's.
- Eighteen platforms more: Nuova Bell (`NUOVA`), with a Bally's numbers, Hankin (`HANKIN`), Game Plan
  (`GAMEPLAN`), Atari's second generation (`ATARI2`), Alvin G. (`ALVING`), Spinball (`SPINBALL`),
  Taito do Brasil (`TAITO`), Playmatic (`PLAYMATIC1`, `PLAYMATIC2`, `PLAYMATIC4`), Zaccaria
  (`ZAC1`, `ZAC2`), Inder (`INDER1`, `INDER2`), Peyper with Sonic and Video Dens (`PEYPER`), MAC
  (`MAC`), CICPlay (`CICPLAY`) and LTD's System III (`LTD3`).
- A Gottlieb System 80's slam tilt is 69 in the hint, its sound test 39. The -1 and -4 of the VPX
  script never reached the ROM from ppuc: a game that has them needs the new numbers.
- *File → Work on Rules Together* leads through what it takes to let others work on a custom game's
  rules without the machine: a private git repository, the invitation, a small table package, a
  try in VPX in the browser, and a text with links to pass on. The handbook has a chapter on it.
- *Export → A table package* has a choice `Without packs` (`ppuc-config table --without-packs`): a
  small package without the PUP and AltSound packs, for someone who works on the rules.
- PUP packs for a Raspberry Pi 3 or Zero 2 W: *Convert PUP Pack for a Machine* asks for the
  machine's Pi and converts to H.264 (at most 1920x1080) for these two, to HEVC for a Pi 4 or 5 as
  before. The page `Monitors` has the same choice for the USB stick export, `ppuc-config
  pup-convert` takes `--codec h264`. Needs a zedmdos image for these Pis with PUP.
- New Game From the Manual sets `Runs without game on` for every coil the ROM fires itself, not only
  for motors: the boards blocked a ball kicked out of a lock or the outhole after the game. Games
  made before need it set on these coils (not on flippers, slings and jets).
- An LED can mix its color from three lamps, as a Stern SAM's ROM drives an RGB insert: `Red from
  lamp`, `Green from lamp` and `Blue from lamp` in place of the number and the color, written to
  `io-boards.yaml` as `red`, `green` and `blue`. Needs board firmware 0.5.16, which the Boards
  window checks, and the ppuc that comes with this change.
- `Mixed colors` for such an LED: the levels the ROM gives its lamps make the color, so an insert
  can also be orange, pink or turquoise. Written as `mixColors`; needs firmware 0.5.11 on every
  board and the ppuc that comes with this change.
- Lamp numbers above 255 (a Star Trek LE's LED boards go up to 339) work with that ppuc, with any
  firmware. A machine with more than 256 lamps is an error.
- All of PinMAME's vendors as platforms: added are BALLY6803, STERN, SPIKE1, GTS1, GTS80 and GTS3.
  Choosing the platform sets its game-on solenoid (WPC 31, SAM 33, System 7 25 ...), a ROM game
  with another one is warned about, and the hint on a switch's number lists the platform's
  cabinet switches, flipper buttons and matrix numbering.
- Switch numbers 0 to -15, as the VPX scripts write cabinet switches (a SAM's coin door buttons
  are -3 to 0). They go to the game folder as 240 to 255, which every ppuc reads; -1 and 0 reach
  the ROM only with the ppuc that comes with this change.
- New Game From the Manual knows WPC-95 (`"platform": "WPC-95"`, the project stays WPC): the
  driver board's own outputs 37-40 (Attack from Mars' saucer LEDs and strobe) become 41-44, where
  PinMAME's tables look for them. They were taken for the 8-driver board's and got 51-54.
- LED strings on the PPUC/CPU: with it as the RS485 bus master, the tree has `PPUC/CPU` under
  `Boards`, with four LED ports for strings with segments and effects (no single lamps, flashers or
  GI). They are written to `cpuLedStripes` of `io-boards.yaml` (ppuc d3e22b1), read back by the
  import, checked as libppuc checks them, and shown in `wiring.md` and the wiring diagram.
- The Windows package can bring ppuc in `ppuc/` beside the tool (ppuc-pinmame, the bus tool,
  the board simulator), found before anything on the PATH: Run and the virtual machine then work
  without installing ppuc. `PPUC_DIR` for `packaging/package-windows.sh`, `PPUC_RELEASE` in CI
  (empty until ppuc publishes a release).
- The virtual machine on Windows: the board simulator exists there now (io-boards, built into
  ppuc's Windows package under `sim/`), and the tool reads its state socket with Winsock, since
  `QLocalSocket` is a named pipe on Windows. `ppuc-io-sim.exe` is found beside ppuc-pinmame or in
  its `sim/` folder.
- A board's first switch makes it polled: `Polled for switches` set to false on a board without
  switches, as an imported `io-boards.yaml` writes it, goes back to Automatic when a switch is
  added, enabled or moved onto it, in the same undo step. Switches added to such a board were
  never read. A board with switches that is not polled is now warned about.
- PUP packs as they are downloaded: `Tools > Convert PUP Pack for a Machine...` (moved from `File`: it
  needs no project) and `ppuc-config pup-convert` take the zip (or its unpacked folder). They find the pack with the
  media, add `PuPCapture` from a sibling folder, and offer the layout options of
  `PuP-Pack_Options/` that the pack's Windows batch files apply (read, never run; `--option N`),
  each with a picture of the screens on the machine's windows. The name is the ROM ppuc-dmd runs
  (`Name (ROM)`). `Main videos full screen, without the pack's frame` (`--fullscreen fill|fit`)
  shows the main videos on the whole window, filled or fitted, for a backbox with a frame of its
  own. `DMD triggers` chooses ppuc-dmd's `[PUP] Triggers`, `Play the pack's sound` switched off
  adds `[Sound] Enabled = 0` for a silent pack, and the dialog ends with the lines
  `ppuc-dmd.ini` needs. `PuPCapture` is never left out of a converted pack any more: a pack that
  lists it as the topper's playlist lost its triggers without a topper.

- `Scorbit` among a variant's packs and rules (`[Runtime] Scorbit` of ppuc 94b6b77): ppuc loads
  Scorbit's plugin for the Scorbit VPX Helper to track the scores.

- `ppuc-config pup-convert` converts a PUP pack for a machine on a Raspberry Pi 4 or 5:
  every video it shows as HEVC (the codec both Pis decode in hardware) at exactly the pixel size
  it is shown at, with `--backglass`, `--scoreview` and `--topper` as `WxH` or `off`. Screens
  that are off are switched off in `screens.pup`, their videos left out; videos with alpha are
  copied and listed. A second run converts only what changed. Needs an `ffmpeg` with libx265
  (`--ffmpeg PATH`, else from `PATH`); `--dry-run` shows the plan.
  In the window: `Tools > Convert PUP Pack for a Machine...`, with the windows and monitor sizes
  to choose, the plan shown before converting, progress and `Cancel`; `Settings > Run > ffmpeg`.
  A machine's monitors have a `PUP window` column (Backglass, Score view (FullDMD), Topper):
  with it, `Export To USB Stick...` and `ppuc-config stick` convert the game's PUP packs for
  those monitors, only what changed on a second export; without it the packs are copied as
  before.

- The tree groups a board's devices like a string's LEDs: under folded headings `Switches`,
  `Switch Matrices`, `Outputs` (of every type), `LED Strings` and `Lamp Matrices`, each only where
  the board has some. A heading's tooltip counts its parts and its right-click menu adds one of
  its kind. Under a heading a part's label leaves its kind out (`15 Shooter Lane`, not `Switch 15
  Shooter Lane`), also under a string's `LEDs` and `Effects`; the number in front is bold, and an
  LED's color is a round dot. Two buttons in the toolbar, `View > Sort Parts` and a heading's
  menu sort them by number (the start) or by name.
- The toolbar can no longer be hidden by a right-click on it: there was no way to get it back.

- The board simulator, ppuc-bus and ppuc-pinmame run in a process group of their own, and
  stopping the Virtual Machine or the Boards window ends the whole group: no board process is
  left behind. A test that goes away leaves no simulator either (it ends with its starter, io-boards
  4ad5d90).

- An IO_16_8_1's switch matrix has `Strobe time (µs)` and `Read delay (µs)` (expert fields):
  how long each column is strobed and when the rows are read, written to io-boards.yaml as
  `strobeTime` and `readDelay` when set. Checked: the read by three quarters of the strobe, and
  not on an IO_16x8_matrix. Firmware 0.5.13 strobes 250 µs and reads after 100 µs by default
  instead of 160 ns and 80 ns.

- From VPX Table creates the devices the game does not have yet: a Create page lists the table's
  switches, coils, flashers and lamps without a match, ticked, with a name from the table
  (`SolTrough` -> `Trough`, `LeftSlingshot` -> `Left Slingshot`), its number and position. They
  are created on no board and, for coils, with no maximum pulse time, so the issues list asks for
  both; one step for Undo.

- The Virtual Machine's "Bus in a Window" is laid out anew: on the left the window's edges, a
  headline and tables of figures (red when something went wrong) and of frames by sender and
  type; the frames beside them; the chosen frame in the details on the right as a heading, what
  it says, a table of its fields and its bytes. The window's edges have handles on the ruler,
  the timeline's help line says how to take them, and a paused bench test says so in the status
  line.

- The Virtual Machine's window of time is changed with the mouse: drag an edge (Shift snaps it
  to a frame's start) or the band on the ruler, or type its edges; the bus summary follows.

- The Virtual Machine reads the bus frames in words, with the project's names: a setting with
  its board, device, key and unit and the acknowledgement that answers it, the coils, lamps and
  switches of output and switch frames by name with what changed, a mapping's device. The list
  of a window says it in a column with the whole in a tooltip, and the details on the right
  decode the frame chosen, what it says first. While ppuc-bus configures the boards the status line counts the acknowledged
  settings; a configuration that fails is a finding, and Stop during it says so in the log.

- The Virtual Machine's timeline keeps its folded groups and hidden kinds when a run starts or
  the variant changes, and remembers them for each project.

- The Virtual Machine's timeline shows the bus: a lane for each sender, every frame as a bar
  over its time on the wire (collisions and wrong CRCs in red), a click on one decodes it with
  its bytes. A click on the ruler takes the playfield and the wiring back to that moment of the
  run (`Back to Live`, or Esc); a drag chooses a window of time whose bus is summed up (frames
  and bytes by sender and type, wire load, host cycle and switch chain times, collisions, damaged
  frames, pauses) and listed, with export as CSV or JSON. The bench's coil and lamp tests can be
  paused; Stop keeps the recording. Needs an io-boards simulator with frame events (io-boards
  4c9a856).

- The Virtual Machine's Wiring tab is live like the playfield: the LEDs of an LED string's chain
  light in their own colour and brightness, the string's data line and an active output's pin
  and wires light with them, and what just changed flashes for a moment (a coil pulse, the next
  lamp of the lamp test). The status line and the timeline name the host on the bus: ppuc-bus in
  the bench, ppuc-pinmame for a game.

- The Virtual Machine's bench runs on ppuc-bus, the program `Run -> Boards...` drives at the
  cabinet, instead of ppuc-pinmame's tests: by hand (a click pulses a coil, for its maximum pulse
  time and at most 100 ms, or switches a lamp), the coil test (every coil in turn) or the lamp
  test (every lamp in turn). It needs no ppuc-pinmame; its log is `ppuc-bus.log`. ppuc-pinmame's
  switch, flasher and LED string tests stay in `Run -> Play With ppuc-pinmame...`.

- `Run -> Boards...` talks to the IO boards: through a USB-RS485 adapter, or on the board
  simulator. It scans the bus (type, firmware and build, why a board last started, high power and
  coin door, counters, diagnostics), updates firmware board by board from ppuc's `firmware/`
  folder or one `.uf2` (by ppuc-pinmame's own rules: older firmware, another build of the same
  version and board types never run on hardware only when allowed; progress, and the version the
  board comes back with), runs a bench with the project (switches live, coil pulses limited to
  their maximum pulse time and 100 ms, lamps, lamp colours, GI), and compares the boards with the
  project's (missing, another type, not configured, firmware too old for what the rules use),
  also in Issues. It drives ppuc's `ppuc-bus`, found beside ppuc-pinmame.

- `Run -> Virtual Machine...` runs the machine without a cabinet: its boards on io-boards' board
  simulator (`ppuc-io-sim`) with their real firmware, ppuc-pinmame on them with a bench test, a
  Lua game or the original ROM. Three tabs show the same run: the playfield (what is closed, lit
  and firing; a click presses a switch, Shift-click holds it), the wiring diagram with the same
  drawn over it, and a timeline of what followed from what (a fast switch's kick on its board, an
  output the game set after a switch). A selection is the same in every tab. What the run finds
  (a switch no board serves, an output that stays on, a fast switch on another board than its
  coil, a refused setting) is listed in Issues. The coin door is closed at the start, as in a
  cabinet. Needs a ppuc-pinmame whose libppuc has the simulator's transport (libppuc 538bfdf).
  The tabs show the chosen variant: its own playfield picture over the machine's, its devices and
  its wiring. The timeline is a logic analyser's (like sigrok's PulseView): a track for every
  switch, output, lamp, flasher, GI and LED, grouped by board and folding away, with every
  change of the whole run kept (an LED's colour, an output's power); the wheel zooms around the
  mouse from a microsecond to the whole run, dragging scrolls, and it follows the run until
  scrolled back. `Switches`, `Lamps` and `Coils` show or hide every track of a kind; off is a
  thin baseline, on a raised bar. Every run writes a log folder (`ppuc-pinmame.log`,
  `ppuc-io-sim.log`, `events.jsonl`, under the application data's `logs/virtual-machine/`),
  opened by `Log Folder`. A refused setting is named; damaged frames and bus collisions are
  findings of their own instead of every board "refusing a setting" at once.

- libppuc-check builds libppuc's `BusTransport.cpp` when the checkout has one: it did not link
  against libppuc since the bus became a transport of its own.

- One way for the files git never keeps: the VPX table, the backglass, the PUP and AltSound packs
  and the ROM each have a box on the machine (the default, copied into the project or
  referenced) and on each variant (inherit, its own, or deactivated). A variant plays with its
  own, else its own files beside its table or from its Media page, else the machine's; a
  custom game has no ROM unless it names one. Written games and table folders get them where
  the variant's own files go (the ROM under the ROM's name, the packs below it), so ppuc reads
  the same game folder; the ROM box warns of a name that does not match.

- The agent files come from the window too: a new project gets `AGENTS.md` and the skills in
  its repository when it is first saved as a project folder; opening a project folder whose
  repository has none offers them once; `File -> Write Agent Files (AGENTS.md, Skills)...` writes
  the skills again and keeps an `AGENTS.md`, as `ppuc-config agents --update` does. The
  `AGENTS.md` template tells what the tool does now: machine and variants (sound, attract mode
  and media are a game's), VPX tables and backglasses, boards, bus and wiring diagram (each coil
  on its own pair of wires, the switches on a common ground), the GI from a VPX table and the
  two handbooks, with links to this handbook's chapters.

- A B2S backglass for the machine and each variant (`Backglass (directB2S)` below the VPX table,
  the same choices: copy into the project or reference, embedded on Save As). A variant's table
  gets the variant's, else the .directb2s beside it, else the machine's, written beside each
  table under the table's name (as VPX finds it) with B2S on.

- The GI from a VPX table: `From VPX Table` has a GI page with the table's GI strings (the
  collections the script's GI callback switches by WPC GI number, a proposal where it has none),
  their bulbs (a bulb and its glow as one, effects not ticked) and the game's GI LEDs each gets.
  The playfield page shows the GI LEDs under `Show -> GI`, a sun in its string's colour each,
  placed one after another.

- Boards, from below labels each board with its number only, its place on the bus in a small
  circle, and the last board's termination jumper below it; name, type and jumper hints are in
  the tooltip and the list.

- Boards, from below: the RS485 cable is laid with corners. Dragging the line makes one,
  dragging a corner moves it, a double-click or `Remove Corner` takes it away. The corners are
  the machine's project field rs485.route. The markers keep an insert's size beside the cabinet,
  and the cabinet sketch shows its walls, legs and coin door.

- The wiring as an exploded drawing: `File -> Wiring Diagram...` (and a button on the Wiring
  page) draws the bus and the power between the boards, then every board with each connector
  and what is wired to it, in the wires' colors. The switches share one common ground rail; every
  coil has its own two wires back to its own pair of terminals (on an IO_16_8_1 the +48V beside
  each output, J9 to J11), never bridged, against interference; the 48 V feed comes into the
  board. Matrices are a grid, LED strings a chain. A wire without a color is
  a blank: click it to enter the color on the device. Per variant; exported as a PDF of one page
  per sheet or as SVG, and on the command line with `ppuc-config wiring-diagram`.

- Boards, from below shows the cabinet beside the playfield: a simple sketch with the cabinet
  bottom and the backbox, where boards built in there are placed and turned as under the
  playfield. Put into another area, a board is built in there. The bus master (PPUC/CPU or
  USB-RS485 adapter) has a place too (`Bus master built in`, or outside the machine at a PC),
  and the bus is drawn from it. The sizes of the cabinet bottom and the backbox are fields on
  the playfield page.

- `File -> Open Project Folder...` takes a game repository too and opens the one project
  folder in it (`PPUC_Game_Congo` opens `PPUC_Game_Congo/Congo`).

- A project folder that was moved away is passed over at the next start, and the status bar
  names it; it was imported as a game folder and said only "no io-boards.yaml in the folder".

- A VPX table is imported for real: `Choose...` copies it into the project (`tables/vpx-tables/`,
  ignored by git like all of `tables/`) or references it where it is; a reference can be copied
  in later. Save As takes the project's copies along and offers to embed a copy of each table
  referenced outside the project.

- A VPX or ppuc-pinmame chosen as a folder (`/Applications/VPinballX_BGFX.app/`, with its
  slash) is found: `From VPX Table` said no Visual Pinball X was set.

- The wizard's prompt: a coil on a flasher driver (a gate, an eject: a coil part number, no
  bulb) is a coil, the flipper windings are in `coils` too, and a flipper channel driving a
  post or an eject is no flipper (Congo).

- A board under the playfield turns by a corner: grab one of the chosen board's corners and drag
  it around, in whole degrees, with Shift in steps of 15°; the angle shows while it turns.

- The machine has a VPX table (`Machine -> VPX Table`), a variant one of its own in its place
  (Trinity): a path, relative to the project folder where it can be, never the table itself.
  `From VPX Table` and `Draw Underside` on the playfield page take it without asking; `Choose
  Another Table...` in their menus, or a table to choose when none is set.

- From below, the playfield shows no art: the plywood with its holes and inserts, from the VPX
  table (`From VPX Table...`, `Draw Underside` from the project's own table, or `Underside from
  VPX Table...` from another), kept as project media. The holes are the picture's transparent
  parts and every kicker but an autoplunger. Without a table, plain plywood. Boards built in
  nowhere yet show where their names suggest (`Take Likely Mounts` sets it), and a board placed
  under the playfield is built in there.
- A field that applies only for another's value is shown only then: a USB adapter's resistors
  with a USB adapter as the bus master, a board's polling settings on a polled board, its mount
  and bus place on a real one, AltSound hardware for a custom game (with a ROM, PinMAME says it),
  an effect trigger's number and value with its source. A hidden field keeps its value.

- The boards under the playfield, seen from below: `Playfield -> Show -> Boards, from below`
  mirrors the picture and draws each board `Built in: Under the playfield` in its size (from its
  KiCad outline and the playfield's size, a WPC playfield's when not set), to place and turn in
  quarters or to an angle. The RS485 bus is drawn from the bus master through the boards in the
  order of their `Place on the RS485 bus`.
- The RS485 bus's jumpers: a board's form links its hardware repository with the PCB's size and
  says whether to close its termination (JP2 on an IO_16_8_1, JP1 on the others) and its bias
  (JP1 and JP3 on an IO_16_8_1); the machine's `Wiring` page has the `RS485 bus master` (the
  PPUC/CPU, or a USB-RS485 adapter and its resistors) and the notes for the whole bus. All of it
  is the project's: nothing new in the game folder.

- The machine's boards are under `Boards`, first below `Machine`, above its pages; the entry
  itself shows the boards as a table.
- Sound, attract mode and media are a game's, not the machine's. `Sound` (`[Audio]` levels,
  the music's gap, `[Speech]`) and `Attract Mode` (`[Attract]`) are pages of each variant now,
  beside its `Media` with the translites, the music list and the packs. The machine keeps the
  hardware: displays, monitors, the sound card's `Rate` (on `Operation`), wiring and boards.
  A slide can name the variants it is in, as a rule can. Dirty Harry and Trinity can now have
  different levels, music, translites and slides.
- The machine's files are a pool, `Machine -> Shared Files`: every variant takes them into its
  game folder unless it leaves one out (`Remove` on its `Media` page, `excludeFiles` in the
  project; `Take Again` brings it back) or has a file of its own by the same name. One copy of a
  track or a picture serves every game that wants it.
- An older project opens with the machine's sound, attract and music settings copied into every
  variant; a value a variant had set stays. Its files stay shared. The game folders keep their
  format: one `ppuc.ini` each, nothing new for ppuc to read.

- An LED can have a lamp number of its own in some variants (`Variant number`, `Variant number
  in`, expert fields): the ROM's lamp stays its `Number`, the variants named write the other one
  into their `io-boards.yaml`. A custom game lights apart what the ROM drives by one lamp, such as
  Dirty Harry's two upper jets on lamp 84. One field without the other is a warning.

- PPUC's scoreboard comes first on VPX's Backglass and ScoreView windows: a custom game with a
  scoreboard writes `Priority.PPUC_Scoreboard = 100` into its table's `<Table>.ini` (a priority
  the project's file sets stays), and `Install PPUC Plugin Into Visual Pinball X...` sets it in
  `VPinballX.ini`. On a cabinet that ranked PUP higher, the backglass showed PUP's scene alone,
  without the B2S and the scoreboard.
- Numbers in the files keep their decimal point on a German (or other decimal comma) Linux
  desktop: a playfield position was written as `0,25` and read back as 0. The widget tests
  failed there for the same reason; CI runs the tests on Linux once more with `de_DE.UTF-8`.
  The README names the packages to build on Debian and Ubuntu.
- A board's form shows a photo of its type below `Type` (IO_16_8_1, IO_16x8_matrix, Opto_16,
  Out_8x10); a click shows it large to zoom. Virtual boards show none.
- Exports leave out the author's files: scripts (`.py`, `.sh`, ...), spreadsheets and documents,
  and source files of pictures, sounds and videos (`.psd`, `.xcf`, ...). They stay in the
  project. Copies an older export left in a table folder's game folder are removed on save.
- A table package holds only what the table needs: the files the project writes into the table
  folder. A backup copy left in the folder, VPX's `<Table>.info`, old files of the game folder
  and the ROM (a manufacturer's) stay out.
- Saving shows its progress: a save that takes a while opens a progress bar that names the file
  or table folder being written and moves a step for each, while the window is drawn on.
  `project::SaveOptions::progress` reports the steps; `ppuc-config save` is unchanged.
- A board's address DIP switch: beside a board's `Number` the form draws its ADDRESS switch as it
  must be set (switches 1 to 4, ON or OFF) and says it in words, following the number and the
  type. The boards read switches 1 to 3 only, so the numbers are 0 to 7; a higher number is
  shown in red and is an error of the check. `wiring.md` shows the switch for every board, in
  place of the selector value.
- Pack editors on the Media page: `Edit...` (or a double-click) on a PUP pack edits its
  triggers, playlists and screens, on an AltSound pack its `altsound.csv` (with PPUC
  libaltsound's groups, stops, loop points and ducking columns); `Empty Pack...` starts one.
  Videos and samples are added from files, problems VPX would trip over are listed, and lines
  nobody changed are written back byte for byte. One undo step per editing.
- `Run -> Install PPUC Plugin Into Visual Pinball X...` (and `ppuc-config vpx-plugin`) installs
  VPX's PPUC plugin from ppuc's plugin zip into VPX's settings folder, the one in `Settings ->
  Run` or VPX's usual one, and switches the PPUC, PUP and AltSound plugins on in its
  `VPinballX.ini` (the old one kept as `.bak`). VPX's own app, signed on macOS, stays as it is;
  on macOS the plugin's quarantine is taken off.
- A table folder renamed by a new title of the machine or the variant, or a new ROM, keeps its
  files: the save moves the folder, its game folder and everything in them (the table, its
  backglass, the ROM, the packs, NVRAM). Before, a title set in `project/game.json` and saved
  with `ppuc-config save` lost the variant's local files. `tables/.index.json` now names each
  table folder's variant.
- A handbook's window shows the pictures its Markdown names beside it (`handbook/map.jpg`), and
  `Export PDF...` writes the handbook as an A4 PDF laid out for print: a picture before the first heading as the cover, chapters on new pages,
  room above headings, maps (pictures taller than wide) floating right with the text round
  them and their section on a new page, other pictures about half the width, tables kept on
  one page where they fit; links to a heading (`#anchor`, as GitHub names it) jump to it (not with
  Qt 6.4, the Linux packages' Qt, which writes no link targets into a PDF).
- A custom game's Scoreboard page plays the variant's video modes (`Play Video Modes`): ppuc's
  `ppuc-video-play` opens them in a window on the scoreboard, played with the keyboard, with
  their sounds, from the variant as it is (unsaved changes too).
- The mouse wheel scrolls the page: a number box, a list or a slider changes its value by the
  wheel only once it has the focus (a click or Tab), no longer when it passes under the pointer.
- Blockly rules are edited with blocks: the rule's page has the blocks editor (config-tool's
  blocks and toolbox) and the Lua they make, only to read. Every change makes the Lua again and
  is one step to undo. On macOS the editor is in the window (Qt WebView on WebKit; the package
  has its plugin, not Qt WebEngine's); on Windows and Linux it opens in the web browser, which
  the tool serves on 127.0.0.1 and takes the changes from. A Lua rule with kept blocks goes
  `Back to the Blocks`. A new rule is built with blocks with `Add Rule With Blocks` in the rules'
  menu, or `Build With Blocks` on a Lua rule whose Lua is empty.
- A rule's page: its details beside the Lua fit their width (narrower Lua, no part of them cut
  off), and a rebuilt page no longer leaves its old Details button behind.
- Rules made with config-tool's Blockly: their Lua is made from their blocks with Blockly's own
  Lua generator and config-tool's blocks, run in Qt's JavaScript engine (no browser). A Lua that
  differs from its blocks is a warning; the rule's page makes it from the blocks again or makes
  the rule a Lua rule. `ppuc-config blockly [--write]` does the same; `ppuc-config check` warns.
  The command line tool links Qt Core and Qt Qml for it.
- A custom game's `Scoreboard` page: the scoreboard as ppuc draws it (ppuc's
  `ppuc-scoreboard-preview`), with players, ball, language, values and a callout made up for the
  preview; each value the layout shows and the rules (or the kit) that set it; the player and
  ball variables; the files it names, a missing one an error; `scoreboard.yaml` edited in the tool;
  the preview at full screen, on the screen chosen, at its size.
- A project changed by another program while it is open (Claude Code, git, `ppuc-config`, an
  editor) is noticed when the window comes to the front or the folder changes: `Reload` or `Keep
  This Version`; `Save` asks before it writes over such a change.
- `ppuc-config agents <project folder>` writes an `AGENTS.md` and three Claude Code skills
  (`reverse-engineer-rom`, `fill-gaps-from-sources`, `add-mode`) into the project's repository;
  `ppuc-config new-variant` adds a ROM-less Lua game and `ppuc-config add-rule` a rule, so an agent
  never writes a component's file by hand.
- Play With ppuc-pinmame and Play In Visual Pinball X show which program they run, with
  `Choose...`: one chosen there is kept as in Settings -> Run. Without one found, the dialog opens anyway and asks for it instead of
  only warning.
- The overview's count of a step's errors or warnings is a link: the Issues panel lists just
  those and the first opens; `Show All Issues` lists them all again.
- Packages for Windows, Linux (AppImage) and macOS, built by CI, with the command line tool in
  each; the PPUC logo as the application icon.
- The project file `.ppuc`: a zip holding the game folder `ppuc-pinmame` runs and, beside it, the
  project (one entry per board, switch, output, LED string and rule, each with an ID for life and
  a revision).
- Import of a game folder (`io-boards.yaml`, `game.yaml`, `ppuc.ini`, `rules/`, assets), plain or
  zipped. An empty list written as `{  }`, as PHP's YAML writes it, is imported as the list it is.
- Project folders: a project unpacked into a folder, for a git repository (`File -> Save As
  Project Folder...`, `File -> Open Project Folder...`, `ppuc-config import <project> <folder>`).
  A save rewrites only what changed and leaves the repository's other files alone.
- `ppuc-config`: `export --variant`, `stick` (all variants for the start menu) and `vpx` (a
  custom game beside a table); `info` lists the variants.
- A rule's page is its Lua, at full height: the rule's fields are in a sidebar on the right that
  can be closed and resized; closed, a bar sums the rule up.
- Table folders: a project folder keeps the table, its backglass, the PUP and AltSound packs and
  the music out of git, in `tables/`, one folder per variant laid out as Visual Pinball X keeps a
  table, written on every save and ready to play. `Export -> A table package` zips one to pass
  on, `ppuc-config table` writes or zips it. `Play In Visual Pinball X` takes the variant's
  table from there. Packs can be added from a folder too. The game in a table folder (and beside
  a table played in VPX) is named after the variant alone: `ppuc/trinity/`.
- The tree's `Tables` are `Summaries` now: the machine's parts under `Machine`, the rules and DIP
  switches under `Variants`.
- `ppuc-config save`, `add-variant` and `wizard`: open and save a project, add a game as a
  variant, and build a game from the manual's device data, without the window.
- The ROM is a local file like the packs: a project folder keeps it in its table folder, out of
  git.
- New Game From the Manual: a flipper's channel follows from its coil numbers (Road Show's upper
  left flipper is on WPC's upper right channel); WPC's game-on solenoid, coin door switch and
  board flippers are set; a coil marked `held` gets a cautious kick and hold, a motor the power
  for its `voltage`. The outputs of WPC's 8-driver board (manual 37-44) keep PinMAME's numbers
  51-58; a flasher is 3 LEDs, or as many as its `leds` gives.
- An output's `Cool-down`: the board keeps a coil or motor off that long after every activation
  (io-boards firmware 0.5.12); refused on a flipper winding. A sling or a jet gets 100 ms proposed
  with its switch and from the wizard; without one, a kick length, a motor's bound or a flasher
  bulb's bound (the board cuts it after 1000 ms, io-boards 0.5.12) is a warning.
- `ppuc.ini` in tiers: the page shows what a game needs (in bold) and what changes how it
  plays; `Show all settings` adds the expert ones. Diagnostics (debug output, bench tests,
  `No*`, `SwitchMonitor`) are no longer offered for the project: `For this run only` in the
  Play dialog passes them to one run, and one a project sets is a warning. The forms of the
  devices, boards, effects and game.yaml's blocks the same way: what a part needs in bold, the
  expert fields with `Show all settings`.
- `ppuc.ini` on pages by task instead of one page by file: the machine's `Displays` (every
  display below it), `Sound`, `Attract Mode` and `Operation`, a variant's `Packs and
  Rules` and its start menu card; every key is on one of them, and there is no page of the file
  as it is.
- A variant's pages by its type, what it needs first: an original ROM's tilt, ball save, switch
  groups and coil-GI mappings (the ROM runs them itself) only with `Show all settings` or when
  something is set on them; a custom game starts with its game flow.
- A project's own entry is its overview, shown when it opens: four steps (machine, wiring,
  games, test run), each with what it lacks and the errors and warnings found there, and a
  button to go there or to play. `File -> New Project` asks what to make: a machine with its
  original ROM, a custom game in Lua, a game from the manual, or an existing game to open.
- The packs' and the rules' switches of `ppuc.ini` follow from what a variant holds unless the
  project sets them: an AltSound or PUP pack, a colorization, a backglass, an enabled rule turn
  theirs on (`Packs and Rules` says what is written).
- What is attached and what a game uses are apart. The machine's `Displays` has every DMD and
  the backbox screen below it in the tree, `Attached` on each DMD (its `Enabled`), a detached one
  grey; a machine may have several. A variant's new `Displays` page says which attached DMDs
  the game uses, whether it shows a virtual DMD on the backbox screen (`[VirtualDMD]` is a
  variant's now, moved into every variant of an older project) and whether it has a scoreboard.
- A colorization (Serum, VNI/PAL) is a pack, added on the media page into
  `pinmame/altcolor/<rom>/`. A `ppuc.ini` value that is ppuc's own default counts as not set, so a game imported
  from config-tool, which wrote every key, shows no more than a new one.
- The library: every file of the project once (a pack as one entry), with thumbnails, videos and
  sounds played in place (Qt Multimedia) and who uses each. The translite, a slide's and the
  playfield's picture, the start menu card's pictures, the music and the packs choose from it,
  a picker with the same preview, or from a file.
- Only the PPUC package's layout: path settings older layouts needed (`[Paths]` ConfigFile, Rom,
  Serial, PinmamePath, Rules, MusicFiles, Translite, TransliteAttract, `[Runtime]`
  AltSoundFolder, PUPFolder) are no longer offered or written; opening or importing a game
  takes them out and says so, `[Paths] Rom` into `[Game] Rom`, `[Paths] Serial` into the
  machine's serial port.
- The machine's monitors (`Displays -> Monitors`): screen number, name and size; the backbox
  screen and a game's virtual DMD choose their screen from them by name. An issue of the
  machine or of a variant shows on the page that has its field, not on every page.
- `Machine -> Manual and Sources`: the original manual (a scan, a link or both) and the rule
  sheets, tips and strategy guides found for the game, each with a tag to cite it by and a note on
  how far to trust it, and the project's other documents, moved there from the Media page. The
  overview asks for the original manual until there is one; nothing of it is exported.
  `Link Local File...` links a file of this computer, such as a scan too big or not free to
  share, without copying it into the project; a link typed as a path (`/...`, `~/...`, `C:/...`)
  opens the local file too, and a file no longer there says so.
- An LED effect plays in a preview, on its page and below the LED effects' table: a line of
  LEDs across the window, as many as its segment or string has, run by WS2812FX at io-boards'
  version (`libs/WS2812FX`) with the effect's settings as libppuc sends them.
- LED effect names follow WS2812FX's modes at io-boards' version: 64 is trifade, 66 heartbeat,
  68 multi_comet, 69 flipbook, 70 popcorn, 71 oscillator (they were offered one or two numbers
  off, as libppuc's name table has them).
- The tree lists a string's LEDs by their position on it, and its LED effects under `Effects`,
  first.
- LED positions count from 1 everywhere in the tool (the LED's form and table, segments, GI runs,
  messages, `wiring.md`); io-boards.yaml keeps counting from 0, as the board does, and the tool
  maps between the two as it maps a port's label to its GPIO. `wiring.md` lists every position of
  a string up to its amount, the free ones as `not used` or the segment covering them.
- The playfield picture zooms (Cmd/Ctrl and the wheel, a pinch, `+`, `−`, `Fit`) up to 800 %, for
  reading a scanned location page and placing devices precisely.
- The library's preview zooms a picture the same way, and shows a PDF (a scanned manual) in place,
  page by page and zoomable, where Qt PDF is built in (an optional component; with Homebrew, point
  `Qt6PdfWidgets_DIR` and `Qt6Pdf_DIR` at qtwebengine's `lib/cmake`).
- An issue is a link: one click goes to the part or page with its field, the field focused,
  Show all settings switched on when the field is an expert's.
- The handbook along the window's structure: Getting Started (new project, overview, first
  steps), Machine and Games instead of Game Settings, the chapters in the order of the work.
- `Settings -> Run -> VPX settings folder`: Visual Pinball X starts with `-PrefPath` on it, a
  settings folder with the PPUC plugin of its own.
- lua-language-server in the rules editor, when it is installed: its warnings marked beside the
  checks', a tool tip for the name under the mouse, and F12 or Ctrl+click to the definition, in
  another rule too, and a note naming the file for ppuc's API and the game kit. It sees the variant's rules as ppuc loads them, ppuc's API and the game kit.
- Import of config-tool's downloads as they are (`.tar.gz`), the game folder and the content
  export alike, in the window (`File -> Import config-tool Download`, `File -> Open`) and with
  `ppuc-config`.
- Export of the game folder alone, without the project (`File -> Export...`): one variant to a
  folder or a zip, all variants as a games folder for `ppuc-menu` with their start menu cards, or
  a custom game for Visual Pinball X beside its table with `<table>.ppuc.yaml`.
- `ppuc-config`: `info`, `import`, `export`, and `check`, which runs libppuc's own validator on
  the generated `io-boards.yaml`.
- LEDs, effects, switch and lamp matrices and DIP switches are components of their own; the
  switches and coils `game.yaml` names follow when they are renumbered.
- Import from config-tool's content export (`File -> Import From config-tool Content Folder...`,
  `ppuc-config import <content folder> <new.ppuc> --game <title>`): boards, devices, LEDs,
  effects, matrices, DIP switches, rules, ppuc settings and the ROM, translites, colorization and
  music; what is not carried over is listed. The game's description comes as text, without
  config-tool's HTML.
- The editor window: the game's boards with everything on them, the DIP switches and the rules;
  a form per part with the fields it has (connectors by their numbers, as config-tool counts them, references by name), Lua
  for rules, add and delete from the tree, undo and redo.
- The game's settings as pages: tilt, ball save and the game without a ROM (`game.yaml`), switch
  groups, coil-GI mappings, and every `ppuc.ini` setting with ppuc's own description.
- Copy and paste of parts with what belongs to them, within a game and between games
  (`Edit -> Copy`, `Paste`, `Duplicate`); duplicating an output takes its effects along, and
  boards, strings and matrices can be duplicated too.
- The handbook in German too, shown in the language of the user interface.
- The user interface in German, chosen in `Settings` or by the system's language.
- Settings (`File -> Settings...`, on macOS in the application menu): the theme (light, dark or
  as the system has it) and the language.
- Variants (docs/VARIANTS.md): a project is one machine and one or more games, the original ROM
  and custom games. The game's ROM, engine, `game.yaml`, switch groups, coil-GI mappings, DIP
  switches and its `ppuc.ini` keys are a variant's; imports, older projects and new games get one
  variant. Rules and board effects can be limited to some variants. The tree shows `Machine`
  (its settings, playfield, wiring, media, boards and slides), `Variants` (each with the pages of
  its engine, its start menu card and its rules) and `Tables`. Rules are effects, which run beside
  any game, or game rules, which run only in custom games; each is under the variants it runs
  in.
- Run: play a variant with ppuc-pinmame (on the boards through a USB-RS485 adapter, on the desk,
  or without boards) or a custom game in Visual Pinball X, from the tool, with its output in a
  window. Where the programs are is a setting.
- Export to the machine's USB stick: every variant into its games folder for ppuc-menu (`ppuc`,
  as zedmdos's `/userdata/ppuc`).
- Every field explains itself in a tooltip, on its name too. A device's two wires are fields of
  their own (an output's power and ground, a switch's input and ground, a matrix switch's row and
  column), and wiring.md shows them under the right headings.
- A variant's own files (`Media` of a variant): its ROM, packs, backglass, scoreboard or
  translite, in its game folder only, over the machine's file of the same name; imports put the
  game's files on its variant.
- Another game of the same machine added as a variant (`File -> Add Variant From...`): a
  download, a game folder or a project, with its DIP switches, rules and files; where its wiring
  differs from the project's is listed.
- Several projects open at once, each under a root of its own in the tree; `File -> Close
  Project` closes one. The project files open at quit are opened again at the next start.
- Levels (an output's power, an effect's intensity, an LED string's brightness) in percent,
  written as 0 to 255.
- Back and forward through what was shown, as in a web browser: the arrows at the top of the
  window and `View -> Back`, `View -> Forward`.
- The checks' issues, undo labels, import and save messages and the wizard's errors and notes
  in the language of the user interface too; `ppuc-config` stays English.
- A project file runs as it is: `ppuc-pinmame --game flash.ppuc`, or the file in `ppuc-menu`'s
  games folder (needs ppuc 05971bf or later).
- The wizard, as config-tool's: a new game from the manual's tables through an AI chat's JSON,
  with a preview of boards, flippers and what is worth knowing (`File -> New Game From the
  Manual`). Playfield positions are config-tool's (y from the flipper end), drawn on location
  pages through their corners, which can be set by clicking them.
- From config-tool: runs of GI LEDs in one go (`Add GI Run...` on an LED string), the order of
  rules and slides by dragging (`Order...`), segment LEDs kept in line with a string's
  segments, shifting LEDs along their string and counting LEDs per kind in the LEDs' table.
- The names rules call devices by (`emGame.names`) on the `Game Without ROM` page; switch groups
  and names follow their switches and coils when they are renumbered or deleted.
- The handbook in the window: `Help -> Handbook`, F1 at the chapter about what is shown, with
  search and links between chapters.
- The playfield: location pictures with the switches, lamps and coils placed on them by clicking
  and dragging (`Settings -> Playfield`); manuals and other documents of the project
  (`Settings -> Media`). Both are kept in the project file (`project/media/`), never in the
  game folder; imported from config-tool.
- AltSound and PUP packs: added from their zips on the media page and imported from
  config-tool's content, unpacked where config-tool put them (wrapper folders, ROM name,
  macOS metadata left out, an archive leaving its folder refused).
- Effects in full: modes by name, an LED effect's one to three colors with pickers, gamma, fade
  rate and size, triggers by a switch or a lamp on the board itself, and an LED string's
  numbered segments; checked as libppuc checks them.
- `wiring.md`, as config-tool wrote it: per board what is on which connector, the matrices'
  lines, LED strings, free connectors and cable colors; shown in the window
  (`File -> Wiring`), saved from there or with `ppuc-config wiring`. Cable colors are a field
  of switches, outputs and matrix switches.
- Slides for attract mode: title, text, duration, a picture several slides may share, and
  markers placed on it with the mouse (number, arrow start or side); generated as
  `slides/slides.yaml` with the music credits at the end, imported from game folders and from
  config-tool's content (published or not, pictures once each).
- Media: the translites for the game and attract mode with a preview, the music with the titles
  and credits ppuc's song chooser shows (`music/tracks.yaml`, also from config-tool's content),
  and the other files of the game folder, to add, replace, remove and save.
- Tables of all parts of a kind (switches, outputs, LEDs, ...), sortable, to change many at
  once: a field set in all selected rows, copies with the next free numbers and connectors,
  renumbering, deleting; each one undo step.
- A color picker for LED colors, offering the game's colors; color swatches in the form, the
  tables and the tree.
- The rules editor: Lua with colors and line numbers; completion of ppuc's functions and
  handlers, Lua's words and the game's switches, coils and lamps by name; handler skeletons; the
  signature of the function at the cursor. Rules are compiled with Lua 5.5 while they are edited:
  syntax errors at their line, and warnings for unknown ppuc functions, handlers ppuc never
  calls and switch, coil and lamp numbers the game does not have.
- The checks of config-tool and libppuc while editing, in an Issues panel: connectors a device
  cannot use, shared connectors, duplicate numbers, coil protection, matrix rows and positions,
  LED positions, fast-flip switches on another board.
