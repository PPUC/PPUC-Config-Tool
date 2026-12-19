# From a ROM to a Lua game, inside the tool

Status: **concept (2026-12-19). Nothing is built yet; implementation comes later.**

The goal: someone downloads config-tool-qt and starts converting a Williams WPC machine to a
ROM-less PPUC Lua game without knowing the WPC OS, 6809 code or wpc-re's scripts. They bring a ROM
and the operations manual, look at what comes out, and play it. The tool supplies the toolchain and
leads them through the stages. An agent (Claude Code with the `reverse-engineer-rom` skill) does the
analysis and writes the Lua.

## Where we are

Everything needed exists, but it is spread over five checkouts and assumes their layout:

- **config-tool-qt**:
  - *File → New Game From the Manual* and `ppuc-config wizard` turn the manual's tables into a
    project with a ROM variant.
  - The project holds the machine, the variants, the Lua rules, two handbooks and the sources
    (M1, R1 …).
  - The tool writes `AGENTS.md` and the skills into every game repository: `reverse-engineer-rom`,
    `fill-gaps-from-sources` and `add-mode`.
- **wpc-re** (GPL-3.0, being prepared as `PPUC/wpc-re`):
  - OS label files per WPC OS version, in `wpc/`.
  - The table decoders, label porting, orphan-code finder, scenario harness and sound tools, in
    `tools/`, plus a ROM-free test suite (`tests/run.sh`).
  - No games any more: each ROM's analysis (`gen.sh`, labels, specs, harness, `GAPS.md`) lives in
    its game repository as `analysis/`.
- **ApexII** (MIT, Walter Haslbeck): the disassembler, assembler, `apexini`, `apexmatch`,
  `apexpatch`, `apexmeta` and `apexdmd`. Built with `make apexcli`; Linux first, macOS works.
- **ppuc**: the Lua game kit (`lua/kit/`), its simulator (`sim.lua`) and the Lua interpreter's
  sources.
- **PinMAME** (our fork, through ppuc's build): libpinmame for `tools/pinmame_probe`. With a patched
  trace ROM, it replays scenarios and logs the ROM's events as reference traces.

Four games went through this (T2, Road Show, STTNG, Dirty Harry). Their `GAPS.md` lists record what
still needs a person.

## What a newcomer must not have to do

- Clone five repositories next to each other and build ApexII, the probe and Lua.
- Know which OS version the ROM runs, or port labels to a new one by hand.
- Find the table addresses for `gen.sh` by reading hex (master table, switch, flipper and deff
  tables, name tables).
- Learn where specs, scenarios and rules live in two repositories.

## Design

### 1. A toolchain the tool brings along

The release packages carry, per platform (macOS arm64/x64, Linux x64, Windows x64):

| Part | How it ships |
|---|---|
| ApexII command-line tools | Built in config-tool-qt's CI from a pinned ApexII SHA, in the app bundle |
| wpc-re `tools/` and `wpc/` | A pinned snapshot in the bundle (data and Python, no build) |
| Python 3 | An embedded runtime (python-build-standalone) with numpy for the sound tools |
| Lua + game kit + `sim.lua` | From ppuc at the pinned SHA, like the kit the tool already knows |
| libpinmame + `wpc_probe` | Built against our PinMAME fork in CI |

- A **Tools page** (Preferences or *Help → Toolchain*) shows each part, its version and whether it
  runs. A developer can point any part at a local checkout instead; that is today's layout.
- `ppuc-config toolchain check` does the same on the command line. The skill calls it first.
- Pins follow the stack's rule: one SHA per part in one file, bumped on purpose.

### 2. The analysis lives in the game repository

Done for the four reference games (2026-12-19): their analyses moved from `wpc-re/games/<rom>/`
into `analysis/` of their game repositories, and the tools take an analysis folder.

- For a new game the tool makes `analysis/` in its game repository in the same layout: labels,
  specs, harness, scenarios, traces and `GAPS.md`.
- The reference games' `analysis/` folders are the worked examples; wpc-re's `tests/` holds the
  ROM-free regression fixture.
- `gen.sh` becomes a description the tool generates, `analysis/analysis.ini`: ROM, OS file, table
  addresses and options. One runner (`ppuc-config analyse`) executes the same steps on every
  platform; no shell.
- ROMs stay outside git as today: in the variant's table folder, git-ignored.

### 3. Closing the hand-work gaps first

The stages that still need a person decide whether a newcomer can get through. In order:

1. **Find the tables automatically.** Make `wpc_game_tables.py --master` find the master table from
   `apexini hooks` (Road Show GAPS #3), and read the switch, flipper, deff and name tables from its
   rows. Then `analysis.ini` needs no hand-found addresses.
2. **Recognise the OS version and port its labels.** `apexmeta` → OS version → a shipped
   `wpc/os_*.ini` if there is one. If not, run `port_os_labels.sh` from the nearest known version,
   show how many routines matched, and record the result in `GAPS.md`. Today four OS versions are
   covered: 2.46, 3.35, 3.49 and 3.8.
3. **Pick the language copy of test-mode names automatically** (Road Show GAPS #4).
4. **Make the probe's machine description a generated file** (`probe_machine.ini`) from the project
   and the decoded tables.
5. Walk every `GAPS.md` item marked *open* and either fix it or name the stage where the user must
   decide.

### 4. A "ROM → Lua" page

The page sits on the ROM variant in the tree. It lists the stages of `reverse-engineer-rom` with a
state each:

| Stage | Done when | Who does it |
|---|---|---|
| 0. Inputs | ROM zip and manual in the project, ROM name known | User (file choosers) |
| 1. Machine | Manual tables imported, `ppuc-config check` passes | Wizard + user checks |
| 2. ROM identified | OS version and game number read, OS labels available | Tool (`apexmeta`, label port) |
| 3. Tables decoded | Switch, lamp, deff and adjustment tables named after the project | Tool |
| 4. Disassembly | Coverage figure, orphan rounds done | Tool |
| 5. Rules as specs | One spec per mode or feature, sources cited | Agent, user reviews |
| 6. Lua game | Lua variant with rules in the project | Agent, user reviews |
| 7. Checked | Scenarios pass against ROM traces | Tool runs, agent fixes |
| 8. Played | VPX playtest on the table | User (*Play in VPX*) |

- Tool stages (2–4, 7) have a **Run** button with a log pane. Their results are files in
  `analysis/` and are committed.
- Agent stages (5, 6, fixing 7) have a **"Mit Claude Code fortsetzen"** button. It opens Claude
  Code in the game repository with a prompt that names the stage and the skill. Without Claude
  Code installed, the page says what is needed and links the setup.
- Each stage shows what is open from `GAPS.md` and the issues list.
- The state is derived from the files, not stored, so work done outside the tool (terminal, agent)
  shows up.

### 5. The skill follows the page

`reverse-engineer-rom` keeps the stages but calls `ppuc-config toolchain check`,
`ppuc-config analyse` and the scenario runner instead of wpc-re paths. Developer mode (local
checkouts) stays possible.

## Other systems than WPC

The flow is not WPC-specific: manual → project → specs → Lua on the kit → check against the ROM →
play. The analysis stages (2–4) and the probe are. ApexII covers WPC/WPC-S/WPC-95 on the 6809 only.

| System | CPU | What would be new |
|---|---|---|
| Data East, Sega, Stern Whitestar | 6809 | OS labels, table decoders, hardware map, probe machine. The disassembler core fits |
| Williams System 11, System 3–7, Bally/Stern | 6800/6802/6808 | A disassembler core besides ApexII, then all of the above |
| Stern SAM | ARM | Its own toolchain; the SAM → MPF project (cited in wpc-re's `STRATEGY.md`) is the model |
| EM machines | none | No ROM: rules from the manual and schematics (`ppuc/docs/EM_GAMES.md`). Stages 2–4 and 7 drop out |

- To prepare for this, the page and `analysis.ini` carry a **platform** (`wpc`, later `de`,
  `whitestar` …). Each platform is a plug-in set of stage runners.
- For a platform without runners, stages 2–4 show "not available for this system". The skill stops
  there, as it does today.
- EM machines get a short path: stages 0, 1, 5, 6 and 8.

## Before any of this ships

These items from wpc-re's `PUBLISHING.md` are the owner's call. They block shipping the wpc-re
snapshot:

1. wpc-re's licence: decided, GPL-3.0 for everything.
2. Walter Haslbeck's Dirty Harry files moved with Dirty Harry's analysis into its private game
   repository. Still open: many names in `wpc/os_2_46.ini`, `os_3_49.ini` and `os_3_8.ini` come
   from his annotation (wpc-re's `PUBLISHING.md`, item 2).
3. Game and trademark names in the reference games.

Shipping ApexII in the bundle is fine under MIT with its notice in `THIRD-PARTY-NOTICES.md`.
PinMAME's licence must be checked for redistributing libpinmame and the probe.

## Steps, when we start

1. Gaps 1–3 in wpc-re (table finding, OS detection with label port, name language). They help
   every game, with or without the tool.
2. `analysis.ini` and the `ppuc-config analyse` runner; port `gen.sh` of the four reference games
   to it and check that the labels come out identical.
3. Toolchain pins, CI builds of ApexII and the probe, the embedded Python, the Tools page and
   `toolchain check`.
4. The ROM → Lua page with tool stages only.
5. Agent hand-off and the updated skill.
6. A newcomer test: someone who has not seen wpc-re takes a fifth WPC game (a common one on an OS
   version we already have) from ROM to a Lua game that starts and scores. Every point where they
   get stuck becomes a gap.
