# PPUC config-tool (Qt) — design

Status: **draft for review**. Nothing here is decided until the maintainer has
read it. Working name of the repository: `config-tool-qt` (see open question 1).

## 1. Why

`config-tool` is a Drupal 11 site (PHP, DDEV or a Docker image, a database, a
web server, a login). All of that exists to let one person edit one machine's
configuration and download a folder. The desktop editor ColorizingDMD has
shown that a cross-platform Qt application fits the PPUC tool chain better:
it installs like any other program, works offline in the workshop, and is
built by the same CMake/pin conventions as the rest of the stack.

The goal is a desktop application that:

1. edits everything a game author edits in config-tool today,
2. keeps a game in one project file whose contents *are* a game folder
   `ppuc-pinmame` can run, with the same `io-boards.yaml`, `game.yaml`,
   `ppuc.ini`, `rules/*.lua`, slides and assets the Drupal exporter writes,
3. lets several authors work on one game, as ColorizingDMD's team projects do,
4. exports a game for distribution without the project data and its history,
   and
5. imports every game that exists today: the default_content_deploy folders
   in `ppuc_games` and the hand-written YAML of `emdemo` and Trinity.

Drupal-only machinery is out of scope: users, roles, permissions, revisions,
the web server, the Docker image, views, menus, theming.

## 2. What config-tool is today

### 2.1 Content model

Everything is a node of one bundle per thing, linked by entity references.
The game is the root; boards reference the game; devices reference a board;
matrix switches, lamps, LEDs and effects reference their device.

| Bundle | Parent | Fields an author sets |
|---|---|---|
| `game` | – | title, body, platform (term), engine (`pinmame`/`gamecore`), ROM machine name, coin door switch, game-on solenoid, board flippers, switch groups + memberships (free text), coil→GI mappings (free text), tilt (warnings, debounce, blanking, GI off, ends ball only, skip bonus), ball save (enabled, seconds, start on, max per ball), emGame (balls, ball count, players, add player through ball, free play, credits per coin, score digits, bonus timeout, kick pulse, trough settle, replay scores, match), media: ROM, translite on/off, colorization, AltSound, PUP pack, music, manuals, switch/lamp/solenoid location images, wizard source JSON |
| `ppuc_settings` | game | ~115 `field_ini_*` fields, one per `ppuc.ini` key, with defaults in the exporter |
| `i_o_board` | game | number, board type (term: `IO_16_8_1`, `IO_16x8_matrix`, `Out_8x10`, `Opto_16`), slow switches, first in chain, virtual, published |
| `switch` | board | number, pin, debounce, debounce mode (term: standard/fast flip), button, game role, cable colors ×2, playfield x/y |
| `switch_matrix` | board | rows, active low, pulse time |
| `switch_matrix_switch` | matrix | number, position, button, debounce, game role, cable colors |
| `lamp_matrix` / `lamp_matrix_lamp` | board / matrix | rows; number, position |
| `pwm_device` | board | number, pin, type (term: coil, flasher, lamp, motor, shaker), power, hold power, hold power activation time, min/max pulse time, fast-flip switch (ref), stop switches (ref ×2), ball search, dual winding, hold winding, ignore game-on, ROM speed, game role, cable colors, playfield x/y |
| `pwm_effect` | pwm device | machine name, effect (term: sine, ramp down, impulse), duration, frequency, min/max intensity, mode, priority, repeat, trigger (source, number, value) |
| `addressable_leds` | board | pin, LED type (term: RGB…GBWR, 30 orders), brightness, amount, light up, after glow, segments (up to 9 ranges) |
| `addressable_led` | LED string | number, string position, role (term: lamp, flasher, GI, segment), color + white, LED kind (term with picture), playfield x/y |
| `led_effect` | LED string | machine name, WS2812FX mode (term, 57 modes), up to 3 colors + white, duration, speed, segment, reverse, fade rate, gamma, size, mode, priority, repeat, trigger |
| `dip_switch` | game | number, on |
| `rule` | game | Lua source, Blockly workspace (XML/JSON), editor mode (`blockly`/`lua`), weight, enabled |
| `slide` | game | image, text, duration, weight, markers (YAML: x, y, number, pointer, fromX/fromY) |

"Published" is used throughout as the *enabled* switch: an unpublished device
stays in the database but is left out of the export.

Taxonomies are fixed enumerations, shipped as site default content with stable
UUIDs (120 terms: platforms, board types with their pin→GPIO map, PWM device
types, PWM effects, WS2812FX modes, LED types, LED roles, LED kinds, debounce
modes). Game content references them **by UUID**, and they are *not* part of a
game's exported content.

Media types: `rom`, `translite`, `colorization`, `altsound`, `pup_pack`,
`music` (+ attribution), `manual`, `switch_locations`, `lamp_locations`,
`solenoid_locations` (+ playfield corners), `led_kind_image`.

### 2.2 Behaviour beyond plain forms

These carry real knowledge and have to be ported, not just the fields:

| Where | What it does |
|---|---|
| `GamesController::buildYaml()` | the `io-boards.yaml` projection: pin→GPIO via board type, derived `pollEvents`, published filter, sort orders, LED color formatting (`WWRRGGBB` only for LED types with W), effect color slots, roles collected while walking devices |
| `buildGameYaml()` and friends | `tilt`, `ballSave`, `emGame` derived from device roles plus game fields, with defaults and the "half-configured is not exported" rules |
| `buildPpucIni()` | every INI key with its default, the `Engine=script` translation, sections that are filtered when empty |
| `CoilProtection` | refuses a coil nothing would stop; tighter rule for flipper power windings |
| `PpucNodeForm::validateMatrix` | matrix position/row validation |
| `SegmentLeds` | creates one LED per position of a string segment |
| `GiStringForm` | two-step "add a GI string range" helper |
| `GameCascadeDelete` | deleting a game deletes everything under it |
| `Wizard/*` (~3k lines) | "Create game from manual": JSON contract, platform switch/coil numbers (WPC Fliptronic remapping 29–32 → 45–48), board allocation (fast-flip pairs on one board, burst coils spread, cabinet/playfield/backbox, positions), LED string planning, device defaults, the extraction prompt for chat assistants |
| `WiringDocument` | `wiring.md`: per board, what is on which connector, with cable colors |
| `rules-editor.js` | Blockly 12 blocks for the `ppuc.*` Lua API, generator to Lua, CodeMirror Lua mode |
| `marker-editor.js` | click-to-place slide markers on a photograph |
| Game folder export | skeleton directories, ROM/translite/colorization/music copies, AltSound and PUP zips unpacked (with zip-slip guard and wrapper detection), `music/tracks.yaml`, `slides/slides.yaml` with de-duplicated images, `README.txt` |

### 2.3 What it writes, and who reads it

| Output | Reader | Notes |
|---|---|---|
| `io-boards.yaml` | `libppuc` `PPUC::LoadConfiguration()` (`src/PPUC.cpp`) | the validator throws `std::runtime_error` with a message; checks every device against `io-boards/src/PPUCBoardTypes.h` |
| `game.yaml` | `ppuc` `src/game/GameConfigYaml.cpp` | `tilt`, `ballSave`, `emGame`; ppuc refuses a block present in both files |
| `ppuc.ini` | `ppuc` (`[Game]`, `[Paths]`, `[Runtime]`, …) and `libdmdutil` (`[ZeDMD*]`, `[Pixelcade]`, …) | |
| `rules/NNNN-name.lua` | `ppuc` `LuaRulesEngine` | filename order, weight prefix |
| `slides/slides.yaml` + images | `ppuc` attract slides | |
| `music/tracks.yaml` | `ppuc` song chooser | |
| `wiring.md` | people | |
| game archive (`/node/{n}/zip`) | config-tool's own importer | default_content_deploy JSON + a reference `game.yml` |

Two drift checks parse the PHP exporter today:
`libppuc/tools/check-schema-drift.py` (hardware schema) and
`ppuc/tools/check-gamecore-drift.py` (`emGame`/`tilt`/`ballSave`). Replacing
config-tool moves the "exporter" corner of the three-way contract into this
repository, and those checks have to be repointed (§7.4).

## 3. The games that exist

| Game | Source today | State |
|---|---|---|
| `flash` | `content/` (default_content_deploy) + a stale `Flash_….yml` export | 221 nodes; the only game with Blockly rules (4 rules, workspaces up to 300 KB) and effects |
| `t2` | `content/` | 239 nodes, no exported YAML in the folder |
| `tmwrp` | `content/` + exported `io-boards.yaml` + assets | 345 nodes; the cold-start test machine |
| `emdemo` | hand-written `io-boards.yaml`, `ppuc.ini`, `rules/` | frozen test fixture, commented YAML |
| Trinity | hand-written `trinity/config/{io-boards,game,bench}.yaml` | started from a Dirty Harry config-tool export (`wpc-re`), maintained by hand since, heavily commented |

Observations that matter for the format decision:

- **The content folders are not clean per game.** `t2/content` and
  `tmwrp/content` each also contain Flash's game node and some of its devices:
  the shared export directory leaked entities between exports (the bug the
  comment in `streamGameZip()` describes). An importer has to start from one
  chosen game and follow references, not take a folder as "the game".
- **Binaries are inlined.** A `file` entity carries the whole file base64-encoded
  in a `data` field: the 14 MB Time Warp translite is one JSON line of ~19 MB.
- **Identity is Drupal's.** Each entity carries `nid`, `_links.self` with the
  numeric id, revision and change timestamps, `uid` users, and
  `_dcd_metadata.export_timestamp`. Re-exporting an unchanged game changes
  files. The `_thumbs/` index must agree with the entity folders or the
  importer silently skips entities.
- **The content predates the current schema.** None of the three games has a
  `ppuc_settings` node or slides; field sets differ by export date.
- **Two of five games were never in default_content_deploy format at all**, and
  the newest, most actively developed one (Trinity) is edited as YAML by hand.

## 4. The project file

### 4.1 Requirements (maintainer, 2026-12-01)

- A new project format is fine; default_content_deploy does not have to be
  the storage format.
- It is **one zip file**, and it may hold project data beyond the game.
- It is as close to the exported game folder as possible: ideally
  `ppuc-pinmame` runs it without a separate export step.
- A game exported for distribution contains **no project data and no
  history**.
- ColorizingDMD's **team feature** is to be adopted.

### 4.2 Options that were weighed

- **default_content_deploy JSON as the storage format.** Rejected. The format
  *is* Drupal: field names such as `field_ini_switch_reply_us`, numeric ids,
  revision timestamps, users, taxonomy UUIDs that live in another repository,
  base64-inlined binaries, and a `_thumbs` index that has to agree with it.
  Its one good idea is kept: one entry per entity, identified by a UUID.
- **A superset of `io-boards.yaml` as a plain folder** (this document's first
  draft). Readable and diffable, but it has no place for per-component
  revisions, so a team merge could only work line by line. It also mixes data
  the machine must not see (disabled devices) into files the machine reads.
- **The runtime files as the only truth, with a sidecar for authoring data.**
  Disabled devices, a renumbered switch and Blockly workspaces have no home in
  the runtime files, and matching the sidecar to devices by number breaks the
  moment a number changes.

### 4.3 Decision: a game folder plus a project part, in one zip

`<name>.ppuc` is a zip archive with two parts:

```
<name>.ppuc
  io-boards.yaml               ┐
  game.yaml                    │
  ppuc.ini                     │  the runtime part: a complete game folder,
  rules/0010-attract.lua       │  exactly what an export for distribution
  slides/slides.yaml, *.jpg    │  writes. Generated from the project part on
  music/*, music/tracks.yaml   │  every save; never edited in place.
  translite-on.png, …          │
  pinmame/roms/<rom>.zip, …    ┘
  project/                     ┐
    manifest.json              │  the project part: the truth the editor
    game.json                  │  reads. One entry per component, each with
    boards/<uuid>.json         │  a UUID it keeps for its whole life, a
    switches/<uuid>.json       │  revision, its author and the time of the
    outputs/<uuid>.json        │  change.
    ledstrings/<uuid>.json     │
    leds/<uuid>.json           │
    effects/<uuid>.json        │
    rules/<uuid>.json, .lua,   │
      .blockly.json            │
    slides/<uuid>.json         │
    media.json                 │
    editor.json                ┘  the editor's own state (not shared)
  team/                        ┐  a team project's state, base versions and
    state.json, base/…         ┘  history, as in ColorizingDMD
```

- **The project part is the truth.** Opening reads `project/`; the runtime
  part is regenerated on every save. A distribution export writes the runtime
  part only, to a folder (a USB stick) or a zip.
- **The runtime part is always complete.** Unzipped, the file is a game folder
  `ppuc-pinmame --game` runs as it is; `project/` and `team/` are folders ppuc
  never looks into. That is the case that works with today's ppuc.
- **ppuc-pinmame reading the zip itself** (`--game trinity.ppuc`) is a small,
  separate change in `ppuc`: unpack the runtime entries into a game folder
  when the file is newer than the folder, then run as today. PinMAME, PUP and
  AltSound read files from folders, so ppuc cannot run straight from inside
  the zip; the unpacked folder is a cache. Its location (beside the file, or
  under `state/`, on the stick) is open question 2.
- **A file without `project/`** — a distribution export, or a hand-written game
  folder zipped up — opens by importing its runtime part (§4.5). Saving then
  adds the project part.
- **A project folder is the same, unpacked** (2026-12-02, for games kept in
  git: a zip's every save is one opaque blob). Saving to a path without the
  `.ppuc` extension writes the entries as files into that folder; opening a
  folder with `project/manifest.json` reads them back. The manifest lists every
  entry the save wrote (`entries`): opening takes only those as assets (and
  whatever is in `project/media/`, put there by hand or a script), and the
  next save removes those the project no longer has. Everything else in the
  folder (a repository's README, its tools, `.git`, hidden files) is not the
  project's and is left alone. A file that would not change is not rewritten,
  so a save that changes one rule changes one file. A non-empty folder without
  a manifest is never written into.
- **Hand edits of the runtime part are noticed.** `manifest.json` records a hash
  of each generated runtime file; one that differs on opening is reported, and
  the editor offers to import the change rather than overwrite it silently.

### 4.3.1 Table folders (maintainer, 2026-12-03)

A game is passed on as Visual Pinball X's folder per table rather than as a
bare game folder: the table (`.vpx`), its backglass (`.directb2s`), the PUP
pack in `pupvideos/<rom>/`, PinMAME's files with the AltSound pack in
`pinmame/`, and the PPUC game in `ppuc/<name>/` with `<table>.ppuc.yaml`
naming it. `<name>` is the variant's own (`trinity`): the table folder
(`dirty-harry-trinity`) already stands apart from other machines' tables. That is where VPX's plugins look, ppuc's VPX plugin already looks
for `ppuc/` beside the table, and ppuc-pinmame is to run the same folder.

- **VPX's settings for the table**, `<table>.ini` beside the `.vpx` (VPX lays
  it over `VPinballX.ini`: a table's windows, say), are a variant's own file
  like any other, kept in the project and in git, written at the table
  folder's top rather than into the game folder (`isTableSettingsFile`;
  since 2026-12-13). `ppuc.ini` is never one: it is the game folder's.
- **Local files** (`core/project/TableFolder.h`): the table, its backglass,
  the ROM (the manufacturer's, not the project's to publish; since
  2026-12-04), the packs and the music. They stay assets of the project as before (a
  variant's under `project/media/variants/<id>/`, the machine's at their game
  folder paths), so every page and export works with them unchanged; only
  where a project folder keeps them differs. A project file keeps them inside.
- **A project folder keeps them in `tables/`**, out of its own entries and of
  git (`tables/.gitignore` ignores everything): each variant's in its table
  folder, `tables/<variant folder name>/`, at their place there; the machine's
  in `tables/shared/` at their game folder paths. Every save writes each
  variant's whole table folder (the game folder, the ROM, the packs, the
  side-load file), so a table folder is always ready to play and to zip.
  Files are copied, never linked (a link would let an edit of one change the
  other); a copy with the source's size and time is not copied again.
- **`tables/.index.json`** lists, per table folder, the local files the last
  save wrote as the variant's own and as copies of the machine's. Opening
  takes every local file found in a table folder as the variant's, except the
  copies; a save removes what it wrote before and no longer writes. Anything
  else (VPX's `cache/` and `user/`, NVRAM, the game's `state/`, a file the
  tool does not know) is left alone, and a file put into a table folder by
  hand is the project's from the next opening. The index also names each
  table folder's variant (its id) and game folder: a table folder is named
  after the machine's title, the variant's and its ROM, so a variant renamed
  since the last save is read from its old folder, and the save moves that
  folder, game folder and all, to the new name (2026-12-13; an index without
  ids is matched when the project has one variant).
- **A table package** is the table folder zipped, one folder inside: the files
  the table's writing wrote there (`writeTable()`'s list), without what playing
  writes, what else lies in the folder, and the ROM (2026-12-14).

### 4.4 Components

A component is what a Drupal node is today, so the importer maps them one to
one and **keeps the Drupal UUIDs**:

| Component | Holds | References (by UUID) |
|---|---|---|
| game (`game.json`, one) | title, the top level of `io-boards.yaml` (platform, coin door switch, game-on solenoid, board flippers, switch groups, coil-GI mappings, mechs), `game.yaml`'s blocks (tilt, ball save, emGame, kit), `ppuc.ini` | the switches and coils `game.yaml` names |
| board | number, description, type, slow switches, first in chain, virtual, enabled | – |
| switch | number, description, port, debounce, debounce mode, button, cable colors, playfield position, enabled | board |
| output | number, description, type, port, power, hold power and time, min/max pulse, flags, cable colors, position, enabled | board, fast-flip switch, stop switches |
| LED string | description, port, LED type, brightness, amount, light up, after glow, segments, enabled | board |
| LED | number, string position, which list of its string (lamp, flasher, GI, segment), color, kind, position, enabled | LED string |
| effect | a PWM or LED effect with its trigger | output or LED string |
| switch matrix, matrix switch, lamp matrix, matrix lamp | as in config-tool | board, matrix |
| DIP switch | number, description, on | – |
| rule | title, weight, enabled, editor mode; Lua and Blockly workspace beside it | – |
| slide | title, text, duration, weight, markers, enabled | image (media) |
| media (`media.json`) | which file of the runtime part is the ROM, translites, colorization, music (with attribution), manuals, location images | – |

Every entry starts with the same change information as ColorizingDMD's `META`:
`id`, `revision` (a UUID, new whenever the content changes), `author`,
`modified` (UTC milliseconds), and a content hash. Unknown keys are kept as
they are, so a newer tool's data survives an older one's save, and keys of the
hand-written files that config-tool never knew (Trinity's `kit:` and
`emGame.kickRetries`, emdemo's `outhole`) are not lost.

The entries are JSON, as in ColorizingDMD, so the change information and the
types are unambiguous. The runtime part stays YAML and INI: that is what ppuc
reads.

References are UUIDs, never numbers. Renumbering a switch changes one entry;
an output's `fastFlipSwitch` follows by itself. Numbers are resolved when the
runtime part is generated.

**Game roles become references (decided in the implementation, 2026-12-01).**
config-tool put a role on a device (`trough`, `tilt`, `troughKick`) and built
`game.yaml`'s numbers from the roles. The tool instead keeps `game.yaml`'s
blocks as they are and stores the switches and coils they name as references,
at the places ppuc's `src/game/GameConfigYaml.cpp` reads a switch or a coil
(`runtime::gameBlockReferences()`). That is one source of truth instead of two,
keeps the keys config-tool never had (Trinity's `kit`, emdemo's extras), and a
renumbered switch still follows. A reference to a removed or disabled device is
reported when the runtime part is generated, which covers what the role design
guarded against. Lamps stay numbers: one lamp number may light several LEDs.
The editor can still show a device's part in the game ("tilt switch") by
looking the other way. config-tool collected switch, coil and lamp roles in one
list, so a lamp with the role `tilt` would have become a tilt switch; the
importer takes switch roles from switches and lamp and coil roles from outputs.

### 4.5 Importers

1. **default_content_deploy** (a `content/` folder or config-tool's
   `/node/{n}/zip` archive). Lists the game nodes, the user picks one, and the
   importer follows references from it: the folders in `ppuc_games` hold
   leaked entities of other games (§3). Taxonomy UUIDs map through a built-in
   table of the 120 site terms, inlined files are decoded into the runtime
   part, connector pins become GPIOs, and the free-text switch groups and coil-GI
   mappings become structure. Every field without a place in the new model is
   reported, not dropped silently.
2. **A runtime game folder** (`io-boards.yaml` [+ `game.yaml`] [+ `ppuc.ini`]
   [+ `rules/`, `slides/`, `music/`]), also zipped: the inverse of generating
   it. Switch and coil numbers in `game.yaml` become references; old files with `emGame:`/`tilt:` in `io-boards.yaml`
   (emdemo) are read as well. This covers emdemo, Trinity and any game folder
   on a USB stick.

**Acceptance test:** import → generate → compare the parsed YAML trees (not
the bytes) with what config-tool exported from the same content, and with the
hand-written files of emdemo and Trinity. Every difference is either explained
in the test or a bug.

As implemented: Flash's archive export (`ppuc_games/flash/Flash_….tar.gz`)
holds the content and what the exporter wrote from it at the same moment; the
import generates the same wiring and game blocks, the same `ppuc.ini` keys and
values, and byte-identical rules. The only differences are what the exporter
gained after the archive was made (board types, five INI keys). `t2` and
`tmwrp` have no export from the same moment as their content: `tmwrp/content`
is older than `tmwrp/io-boards.yaml` (a switch moved from pin 17, an output
connector, to pin 15 in between), so the import reproduces the fault the later
export had fixed, and libppuc refuses it. Import Time Warp from its
`io-boards.yaml`, or export it from config-tool again.

## 5. Teams

> **Paused (maintainer, 2026-12-01).** Whether team projects fit this tool is
> open again. An implementation of what follows is on the branch
> `team-feature`, not in `main`.

ColorizingDMD's team projects carry over almost unchanged, because the project
file has the same shape: components with lifelong UUIDs and revisions.

- A team has a GitHub repository holding `claims.json` and change packages,
  never the project. The project file goes to the partners once.
- **Share My Changes** writes a change package: every component whose revision
  differs from the common one, deletions, and the author's comment.
  **Merge Changes** takes partners' packages in order: what only they changed
  is taken; what both changed is a conflict resolved per component (mine,
  theirs, with the common version from `team/base/` beside them).
- **Claims**: the first edit of a component claims it; partners see it
  read-only within seconds. For a game, claiming whole groups matters more than
  for frames: "I am wiring board 3" should claim the board with everything on
  it, and "I am doing the attract rules" the rules.
- **History** lists every package shared and merged, with author, comment and
  what it added, changed and deleted — named as the game names them ("Switch
  23 Left Outlane changed").

What is specific to a game:

- **Uniqueness across components.** Two authors can each add a switch 23. A
  merge that would produce a duplicate number (or two devices on one port) is
  a conflict of its own, shown with both devices.
- **Large media.** ROMs are small, but AltSound and PUP packs run to gigabytes.
  They change rarely; a change package over a limit goes as a file, as in
  ColorizingDMD (`.ppucchanges` plus a notice in the repository).

The GitHub code (`app/team/`) and the merge logic (`core/team/`) are the
candidates for sharing with ColorizingDMD rather than copying (open question
4).

## 6. Architecture

Modelled on ColorizingDMD.

| | ColorizingDMD | config tool |
|---|---|---|
| Language, build | C++20, CMake ≥ 3.20, Ninja | same |
| Qt | Qt 6, **Qt Base only** (Widgets, Network); oldest supported 6.4.2 (Ubuntu 24.04) | same |
| Core | `core/`: no Qt, static library, everything testable headless | same |
| UI | `app/`: `MainWindow`, side bar `panels/`, `dialogs/`, `team/` | same |
| Undo | edit commands in the core (`core/edit/`), not `QUndoStack` | same |
| Project file | zip via miniz, JSON metadata, entries per component | same, plus the runtime part |
| Tests | plain executables with `run…Tests()` functions, `ctest`; core and widget tests apart | same |
| Dependencies | sibling checkout (`../libserum`) or pinned fetch | yaml-cpp at libppuc's pin; libppuc for validation |
| Handbook | `handbook/en/` (+ `fr/`), built into the app (`Help -> Handbook`) | same; languages open (question 6) |
| Translations | Qt Linguist, de and fr | same |
| CI | GitHub Actions: Windows (MSYS2 MinGW), Linux (Ubuntu's Qt), macOS (install-qt-action), warnings as errors | same |
| Packaging | `packaging/package-<os>.sh`: macdeployqt zip, AppImage, Windows zip | same |
| libvpxhost | `app/vpx/`, optional, for DMD output and PUP testing | not needed for the MVP (§6.2) |

Layout:

```
core/
  value/      the format-neutral tree: ordered maps, scalars with their text
  io/         YAML (yaml-cpp), JSON, zip (miniz)
  model/      the game: components, references, board types and their pins
  project/    the project file: reading and writing the zip
  runtime/    generating the runtime part; importing a game folder
  import/     default_content_deploy
  edit/       edit commands and undo
  validate/   the tool's own checks (coil protection, duplicates, pins)
  team/       claims, change packages, merge, history
app/          Qt Widgets
cli/          ppuc-config: import, generate, export, check, without Qt
tools/libppuc-check/   libppuc's validator as an executable of its own
tests/
handbook/en/
```

**Validation by the real parser.** `libppuc-check` compiles libppuc's own
sources and runs `PPUC::LoadConfiguration()` on a generated `io-boards.yaml`.
It is an executable of its own, so that the tool never has two yaml-cpp builds
in one process; the editor and the CLI run it as a child process. The third
corner of the three-way contract is then the validator itself, not a copy of
its rules.

**Blockly.** ColorizingDMD uses nothing but Qt Base, and QtWebEngine — the
only way to run Blockly inside a Qt application — would be by far the largest
part of every package. Open question 5.

### 6.1 Lua support

The rules editor checks a rule's Lua itself (validate/LuaCheck: syntax, ppuc's API, the game's
device numbers). When lua-language-server (LuaLS) is installed, it adds what a real analysis
gives: undefined and unused names, wrong argument counts, hover documentation and go to
definition across rules. LuaLS is a separate program spoken to over the Language Server Protocol
(app/LuaLanguageServer), not a library: nothing of it is built in, and the editor works without
it. Its workspace (core/lsp/LuaWorkspace) is written into the tool's data folder, per project and
variant: the variant's rules under the names ppuc loads them by, since ppuc runs them in one Lua
state; `library/ppuc.lua`, LuaLS annotations generated from model/LuaApi; `.luarc.json` with the
Lua version and the libraries ppuc does not open turned off; and, for a game with `kit: true`,
the game kit beside the configured ppuc-pinmame as a library. The open rule is sent as it is
typed; the others are rewritten when the form is rebuilt and reported as changed files.

Embedding an IDE (ZeroBrane Studio was asked about) was not chosen: it is a wxWidgets
application, not a widget. Its debugger protocol (MobDebug) is the way to debugging rules later,
which needs a socket in ppuc's Lua first.

### 6.2 libvpxhost

ColorizingDMD hosts VPX plugins for DMD output and PUP testing. The config
tool needs none of that for the MVP. It becomes interesting later for a
preview of a game's slides, scoreboard or PUP triggers, and the bus is already
shared through `libvpxhost` when that day comes.

## 7. Features and priorities

**MVP — replaces config-tool for an existing game**

1. Open, edit, save `.ppuc` files; new project; undo/redo.
2. Boards, switches, switch matrix, lamp matrix, outputs, LED strings and LEDs,
   PWM and LED effects, DIP switches, switch groups, coil-GI mappings, game
   settings (tilt, ball save, emGame), `ppuc.ini` settings.
3. Pin selection per board type; the checks config-tool makes (coil
   protection, matrix, duplicate numbers, pin capabilities) plus libppuc's.
4. The runtime part: `io-boards.yaml`, `game.yaml`, `ppuc.ini`, `rules/`,
   skeleton directories, assets; `wiring.md` as a separate export.
5. Export for distribution (folder or zip, runtime part only).
6. Importers: default_content_deploy (`flash`, `t2`, `tmwrp`) and game
   folders (`emdemo`, Trinity).
7. Rules as Lua, with order and enabled flag; Blockly workspaces kept intact.
8. CLI: `import`, `export`, `check`.

**P1 — teams and authoring comfort**

9. Team projects (§5).
10. Blockly editor, if question 5 says so.
11. Slides with the marker editor; music with attribution and `tracks.yaml`.
12. AltSound / PUP pack import (zip-slip guard, wrapper rule).
13. Bulk tables, copy/paste of devices, GI string and segment helpers.
14. Playfield view: devices placed on the location images.
15. `ppuc-pinmame --game <file>.ppuc` (a change in `ppuc`).

**P2 — game creation and CI**

16. "Create game from manual" wizard (port of `Wizard/*` with its tests).
17. Repointing `check-schema-drift.py` and `check-gamecore-drift.py` at this
    tool; CI that generates every game in `ppuc_games` and checks it.

**Later**

18. Talk to the machine: switch/coil/lamp test through libppuc, firmware update.

## 8. Notes for the implementation

1. INI keys, defaults and descriptions come from `buildPpucIni()` and
   `PpucNodeForm::ppucIniFormSections()`; they become one table in the core.
2. The 120 taxonomy terms become built-in enums; their Drupal UUIDs are kept
   only in the importer's mapping table.
3. The PHP unit tests under `web/modules/custom/ppuc_games/tests/src/Unit` are
   the behaviour spec for the generator, coil protection and the wizard; port
   them with the code they test.
4. Repointing the drift checks changes `ppuc` and `libppuc`; a later change.
5. `pollEvents` is derived (a board with an enabled switch is polled) unless the
   board sets it. Trinity's virtual board has a switch and `pollEvents: false`,
   which the derivation alone would get wrong.

## 9. Open questions

1. **Names.** Repository working name `config-tool-qt`; file extension `.ppuc`;
   CLI `ppuc-config`. Alternatives: `ppuc-config`, `ppuc-studio`, or taking
   over `config-tool` once Drupal is retired.
2. **Where `ppuc-pinmame --game x.ppuc` unpacks to**: answered (ppuc 05971bf):
   beside the file, into `.x.ppuc.game/`, kept, writing only what changed, so a
   gigabyte PUP pack is written once and the machine's state stays.
3. **Git.** `ppuc_games` keeps games in git today. A zip in git is one binary
   blob per save, with no diff. Either the team feature replaces git for games,
   or the tool can also save the same layout unzipped as a folder for
   repositories (`*.ppuc/` directory form).
4. **Shared team code.** Copy ColorizingDMD's `core/team` and `app/team` and
   adapt them, or move the generic parts (GitHub device flow, claims, package
   transport) into a small shared library both tools pin?
5. **Blockly.** QtWebEngine (large, heavy on Linux ARM), a Blockly-like editor of
   our own in Qt Widgets, or Lua only in the editor with existing Blockly
   workspaces kept but not editable?
6. **Languages** of the interface and handbook: English and German, or English,
   German and French as in ColorizingDMD?
7. **Media in the project file.** ROMs, AltSound and PUP packs inside the
   `.ppuc` (one file to hand over, but large), or referenced from beside it?
8. **Variants.** Trinity has a `bench.yaml` besides `io-boards.yaml`. Should a
   project carry variants of the hardware (cabinet, bench)?
9. **Transition.** Is the switch from config-tool one-way, or does config-tool
   stay in use for a while (then a default_content_deploy writer is worth it)?
