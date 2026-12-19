---
name: reverse-engineer-rom
description: Turn an original pinball machine's ROM and manual into a PPUC project - the machine from the manual's tables, the ROM analysed with wpc-re, its rules as specs, and a ROM-less Lua game on ppuc's kit in the project, checked against the ROM. Use when someone starts a new machine, or wants a ROM's rules rebuilt in Lua.
---

# From a ROM to a Lua game

The way Terminator 2, Road Show, Star Trek TNG and Dirty Harry were made.
It is long work in stages; do one stage, show it, then go on. wpc-re
handles Williams WPC ROMs; for another platform, say so and stop before
stage 2. Never commit a ROM: it stays in the variant's table folder or in
wpc-re's `games/<rom>/rom/` (git-ignored).

## 0. What you need

- the ROM's name (`dh_lx2`) and its zip, as a file of this computer
- the operations manual (M1): its switch, lamp and coil tables, its
  adjustments and rule pages; a scan is fine
- the rule sheets and tips players wrote (`fill-gaps-from-sources` finds
  them later; note the ones the author already knows)

## 1. The machine

1. The manual's tables become config-tool-qt's device data: the prompt of
   *File → New Game From the Manual* says the format (config-tool-qt
   `core/wizard/ExtractionPrompt.cpp`). Transcribe page by page; keep the
   JSON beside the manual in the project (`project/media/manuals/`).
2. `ppuc-config wizard <devices.json> <Folder> --title "<Game>"` makes the
   project with the ROM variant. Check the machine values the wizard cannot
   know (game-on, coin door, flipper boards) and the coil classes against
   the manual.
3. AGENTS.md and these skills: config-tool-qt writes them with a new project
   and offers them when it opens one without; or `ppuc-config agents <Folder>`.
4. The manual as source M1, the known rule sheets as R1 …: config-tool-qt,
   *Machine → Manual and Sources*.
5. `ppuc-config check <Folder>`; commit.

## 2. The ROM in wpc-re

wpc-re's `README.md` and `STRATEGY.md` first, then the section of the game
closest to this one (same WPC OS version, same sound board).

1. `games/<rom>/` as the closest game has it: `<rom>.ini`, `gen.sh`,
   `labels/`, `config/` (the project's export: `ppuc-config export`).
2. The OS labels: `wpc/os_<version>.ini`, ported with
   `tools/port_os_labels.sh` when the version is new.
3. `gen.sh` to a fixed point: the switch, lamp and display tables
   (`wpc_game_tables.py`), the adjustments (`wpc_adjustments.py`), the
   orphans and flow stops (`find_orphan_code.py`, `rank_flow_stops.py`).
4. The harness: the probe's machine file
   (`harness/probe_machine.ini`), the trace ROM (`trace/`, apexpatch),
   small named scenarios (`harness/scenarios/*.scn`).
5. Record every finding in the labels and in `games/<rom>/GAPS.md`.

## 3. The rules as specs

`games/<rom>/specs/*.md`, one per area (basics and bonus, devices, each
group of modes, multiball, wizard mode): what starts each feature, its
values and timers, how it ends, with the ROM's labels and addresses. The
ROM's code decides values; where the sources say otherwise, note both with
their tags. What is inferred is marked.

## 4. The Lua game in the project

1. `ppuc-config new-variant <Folder> --title "<Game> (PPUC)" --rom <rom>`:
   a ROM-less variant on the kit; `--rom` is the ROM name a VPX table asks
   for, so the Lua game plays on the ROM's tables.
2. `games/<rom>/project.ini` in wpc-re points at the project and the
   variant (as `games/t2_l8/project.ini`), so wpc-re's tools read the rules
   from here.
3. One rule per mode or feature, `ppuc-config add-rule <Folder> --variant
   "<Game> (PPUC)" --title "..." --weight N`: the numbers the ROM uses, the
   ROM's labels and the spec section in the header comment, ROM
   identifiers only in comments (and in wpc-re's `verify/rom_map.lua`).
   What the kit lacks goes to ppuc's kit, or into GAPS.md.
4. The handbooks: the author's (`AUTHOR.md`: the rules, their sections,
   their specs) and the player's (`HANDBOOK.md` of the variant).

## 5. Checked against the ROM

- offline tests on ppuc's `lua/sim.lua` (`tests/`, `tools/test.sh` as the
  other game repositories have them)
- wpc-re's `harness/run_scenario.py --lua`: the same scenarios on the ROM
  and on the Lua game, event by event
- a VPX playtest on the ROM's table
- `ppuc-config check <Folder>`

Then `fill-gaps-from-sources` for what the trace never reached.
