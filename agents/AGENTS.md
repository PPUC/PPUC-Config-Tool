# AGENTS.md – PPUC Game: {{TITLE}}

A PPUC game project, made and kept with config-tool-qt. `{{PROJECT}}` is the
project folder: the machine, its games (variants), the rules, the handbooks
and the sources.

- `ppuc-config info {{PROJECT}}` lists the variants and the issues.
- config-tool-qt's handbook says how each part works (*Help → Handbook* in
  the tool, or [online][handbook]); this file links its chapters instead of
  repeating them.
- Stack-wide documentation is ppuc's `docs/STACK.md`, the Lua game kit is
  ppuc's `lua/README.md`, how a PPUC game is written is wpc-re's
  `GAME_DEVELOPMENT.md`.

This file was written by config-tool-qt (`ppuc-config agents`) and is yours
from now on: change it as the project needs. The skills are the tool's and
are written again on an update.

## Rules for every change

- **The project is the truth.** Change `{{PROJECT}}/project/` (one JSON
  file per component, `project/rules/<id>.lua` per rule) or use
  config-tool-qt (*File → Open Project Folder*). Never edit the generated
  files in `{{PROJECT}}/` outside `project/` (`io-boards.yaml`,
  `ppuc.ini`): every save writes them again. ([Project files][ch02])
- **New parts through ppuc-config**, not by writing a UUID file by hand:
  - `ppuc-config add-rule {{PROJECT}} --variant "<variant>" --title "<title>"`
    makes a rule and prints its Lua file;
  - `ppuc-config new-variant {{PROJECT}} --title "<title>"` makes a
    ROM-less Lua game.
  - After editing files outside the tool, `ppuc-config save {{PROJECT}}`
    stamps the changes, and `ppuc-config check {{PROJECT}}` must pass.
- **Sources first.** The original manual and the rule sheets, tips and
  strategy guides are on the machine's page *Manual and Sources*, each with
  a tag: `M1` for a manual, `R1` … for the others. Rules and handbooks cite
  them by tag ("R2: 10M at the right orbit"); what is inferred is marked as
  inferred. The ROM's code decides values and logic, the project names and
  wiring.
- **Not in git:** ROMs, packs and VPX tables (and their backglasses). They
  live in `{{PROJECT}}/tables/` (git-ignored), which config-tool-qt writes
  on every save. Never delete that folder: it may be the only copy.
- **Gaps** in config-tool-qt, ppuc or the kit go into GAPS.md, not into a
  workaround in the project files.

## Machine and variants

The machine is the hardware: boards, switches, coils, lamps, wiring. A
variant is a game it runs: the original ROM, or a ROM-less Lua game.
([Machine][ch04], [Games][ch07])

- **A game's things are the variant's:** sound, attract mode, the slides
  and most media decisions (music, packs, the files a game leaves out). The
  machine only holds what all variants share. ([Media][ch10])
- **VPX table and backglass:** the machine's are every variant's default; a
  variant can have its own. A copy goes to `tables/vpx-tables/`
  (git-ignored), or the field references the file where it is. When a
  table is played, the chosen backglass is written beside each table as
  `<table>.directb2s`. ([Machine][ch04])

## Two handbooks

- **The author's handbook** belongs to the project
  (`project/media/manuals/AUTHOR.md`): the rules, their sections, where a
  value comes from.
- **The player's handbook** belongs to each variant (`HANDBOOK.md` under
  `project/media/variants/<the variant's id>/`).
- Every change to what a player or operator sees in a variant – its rules,
  kit behaviour, settings – updates that variant's player handbook in the
  same commit. A new mode is written into the player's handbook first, then
  into Lua.

## Boards and wiring

- **Boards:** each one's mount (under the playfield, cabinet bottom,
  backbox), its place on the RS485 bus (the cable's order, not its number)
  and its place seen from below. The bus master (PPUC/CPU or a USB adapter)
  has a place too. From these the tool draws the bus's route and says which
  termination and bias jumpers to close. ([Wiring][ch05], [Playfield][ch06])
- **Wiring diagram** (*File → Wiring Diagram*, or `ppuc-config
  wiring-diagram`): every board with what is wired to it, in the wire
  colors entered on the devices.
  - **Every coil has its own pair of wires** back to its own pair of
    terminals on the board (+48V and its output). Coil supplies are never
    bridged, against interference.
  - **Switches share a common ground** per board.
- **GI from a VPX table:** GI lamps are LEDs with the role `gi`; their
  number is the GI string as ppuc counts it, WPC GI + 1. ([Playfield][ch06])

## Lua, kit and ROM analysis

- **The game kit is ppuc's** (`ppuc/lua/kit`, tests `ppuc/lua/test.sh`).
  Generic game behaviour goes there, not into this project's rules: if a
  second game would need it, it is the kit's. ([Rules][ch08])
- **Kit add-ons** are for what only some games want (the video modes,
  `kit.video.*`): a folder with its `addon.yaml`, kept in
  `project/media/addons/<name>/` and chosen by a variant (*Kit add-ons*).
  Add or update one with `ppuc-config addon`; PPUC's own are in
  `ppuc/lua/addons/`. Change an add-on where it comes from, not the copy.
- **The ROM analysis is wpc-re's** (`wpc-re/games/<rom>/`: labels, specs,
  scenarios). The Lua rules live here; wpc-re reads them through its
  `games/<rom>/project.ini`.

## Skills

`.claude/skills/` has the steps PPUC games are made by. config-tool-qt
writes them (*File → Write Agent Files*, or `ppuc-config agents --update`)
and rewrites them on an update; this file stays as it is.

- `reverse-engineer-rom`: from a ROM and its manual to a machine and a Lua
  game in this project.
- `fill-gaps-from-sources`: what the rule sheets and tips describe that the
  Lua does not do yet.
- `add-mode`: a new mode from the author's requirement, handbook first.

[handbook]: https://github.com/PPUC/PPUC-Config-Tool/tree/main/handbook/en
[ch02]: https://github.com/PPUC/PPUC-Config-Tool/blob/main/handbook/en/02-project-files.md
[ch04]: https://github.com/PPUC/PPUC-Config-Tool/blob/main/handbook/en/04-machine.md
[ch05]: https://github.com/PPUC/PPUC-Config-Tool/blob/main/handbook/en/05-wiring.md
[ch06]: https://github.com/PPUC/PPUC-Config-Tool/blob/main/handbook/en/06-playfield.md
[ch07]: https://github.com/PPUC/PPUC-Config-Tool/blob/main/handbook/en/07-games.md
[ch08]: https://github.com/PPUC/PPUC-Config-Tool/blob/main/handbook/en/08-rules.md
[ch10]: https://github.com/PPUC/PPUC-Config-Tool/blob/main/handbook/en/10-media.md
