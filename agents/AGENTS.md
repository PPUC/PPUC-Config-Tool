# AGENTS.md – PPUC Game: {{TITLE}}

A PPUC game project, made and kept with config-tool-qt. `{{PROJECT}}` is the
project folder: the machine, its games (variants), the rules, the handbooks
and the sources. `ppuc-config info {{PROJECT}}` lists the variants and the
issues. Stack-wide documentation is ppuc's `docs/STACK.md`; the Lua game kit
is ppuc's `lua/README.md`; how a PPUC game is written is wpc-re's
`GAME_DEVELOPMENT.md`.

This file was written by `ppuc-config agents` and is yours from now on:
change it as the project needs.

## Rules for every change

- **The project is the truth.** Change `{{PROJECT}}/project/` (one JSON file
  per component, `project/rules/<id>.lua` per rule) or use config-tool-qt
  (*File → Open Project Folder*). Never edit the generated files in
  `{{PROJECT}}/` outside `project/` (`io-boards.yaml`, `ppuc.ini`); every
  save writes them again.
- **New parts through ppuc-config**, not by writing a UUID file by hand:
  `ppuc-config add-rule {{PROJECT}} --variant "<variant>" --title "<title>"`
  makes a rule and prints its Lua file; `ppuc-config new-variant {{PROJECT}}
  --title "<title>"` makes a ROM-less Lua game. After editing files outside
  the tool, `ppuc-config save {{PROJECT}}` stamps the changes, and
  `ppuc-config check {{PROJECT}}` must pass.
- **Sources first.** The original manual and the rule sheets, tips and
  strategy guides are listed on the machine's page *Manual and Sources*
  (`project/game.json`, field `sources`), each with a tag: `M1` for a
  manual, `R1` … for the others. A rule's header comment and the handbooks
  cite them by tag ("R2: 10M at the right orbit"). Mark what is inferred as
  inferred. Spec conflicts: the ROM's code decides values and logic, the
  project names and wiring.
- **Two handbooks.** The author's handbook belongs to the project
  (`project/media/manuals/AUTHOR.md`): the rules, their sections, where a
  value comes from. The player's handbook belongs to its variant
  (`HANDBOOK.md` under `project/media/variants/<the variant's id>/`). Every
  change to what a player or operator sees in a variant – its rules, kit
  behaviour, settings – updates that variant's player handbook in the same
  commit. A new mode is written into the player's handbook first, then into
  Lua.
- **The game kit is ppuc's** (`ppuc/lua/kit`, tests `ppuc/lua/test.sh`).
  Generic game behaviour goes there, not into this project's rules: if a
  second game would need it, it is the kit's. What only some games want –
  the video mode games, `kit.video.*` – is a kit add-on: a folder with its
  `addon.yaml` that the project keeps in `project/media/addons/<name>/` and
  a variant uses (its page, *Kit add-ons*; game.yaml `kitAddons: [video]`).
  Add or update one with `ppuc-config addon`; PPUC's own are in
  `ppuc/lua/addons/`. Change an add-on where it comes from, not the copy.
- **The ROM analysis is wpc-re's** (`wpc-re/games/<rom>/`: labels, specs,
  scenarios). The Lua rules live here; wpc-re reads them through its
  `games/<rom>/project.ini`.
- **Not in git:** ROMs, packs and VPX tables. They are in the variants'
  table folders, `{{PROJECT}}/tables/` (git-ignored), which config-tool-qt
  writes on every save. Never delete that folder: it may be the only copy.
- **Gaps** in config-tool-qt, ppuc or the kit go into GAPS.md, not into a
  workaround in the project files.

## Skills

`.claude/skills/` has the steps PPUC games are made by, written by
`ppuc-config agents` (`--update` writes them again from the tool):

- `reverse-engineer-rom`: from a ROM and its manual to a machine and a Lua
  game in this project.
- `fill-gaps-from-sources`: what the rule sheets and tips describe that the
  Lua does not do yet.
- `add-mode`: a new mode from the author's requirement, handbook first.
