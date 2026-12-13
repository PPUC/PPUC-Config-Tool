---
name: add-mode
description: Add a new mode, award, multiball or feature to a ROM-less (script) Lua game of this PPUC project, or change one, from what the author asks for - the player's handbook first, then the Lua rule on ppuc's game kit, a test, and a clean check. Use when someone describes a mode they want in a PPUC game.
---

# Add a mode

The author says what the mode should be; you write it down as the player
will read it, agree on it, and then build it. Read the project's AGENTS.md
first. `ppuc-config` is config-tool-qt's command line tool.

## 1. Gather

`ppuc-config info <project>` names the variants; the mode goes into a
`script` variant. Ask only for what is missing, and propose values from the
game's other modes instead of asking for each:

- how it starts (a shot, a lit insert, a count, an award of another mode)
- what the player shoots, for how long (a countdown, or until done), what
  each shot scores, how it ends and what finishing it awards
- how it stacks with the other modes (priority, group, what it pauses or
  stops, `focus` if only its own points count)
- lamps and the GI colour, sounds, speech, videos, the scoreboard's text
- its name in every language the game has (`kit.i18n.languages`)

## 2. Read

- the variant's player handbook (`project/media/variants/<id>/HANDBOOK.md`)
  and the author's handbook (`project/media/manuals/AUTHOR.md`)
- the rules near it: `project/rules/*.json` (title, weight, variants) and
  their `.lua`; a similar mode is the best template
- ppuc's `lua/README.md` (kit modes, shots, lamps, GI, media, scoreboard;
  the add-ons, such as `video` for video modes, docs/VIDEO_MODES.md: a
  project carries them in `project/media/addons/`, `ppuc-config addon`)
  and wpc-re's `GAME_DEVELOPMENT.md`, sections 5 (a first mode) and 9
  (several modes at once)

## 3. The handbook first

Write the mode into the player's handbook as its other modes are written:
how to start it, what to shoot, what it pays, its names in every language.
Add it to the author's handbook's table of rules. Show the author the text
and change it until they agree. This is the spec; the Lua follows it.

## 4. The rule

```sh
ppuc-config add-rule <project> --variant "<variant>" --title "mode <name>"
```

prints the rule's ID and its Lua file (`project/rules/<id>.lua`). Write the
mode there on the kit (`kit.mode{...}`, `kit.shots`, `self:countdown`,
`kit.score`), with a header comment: what the mode does, the handbook
section, the source tags it follows (`R2`), what is inferred. Use the
game's lamps, switches and coils by the numbers the project has. Behaviour
another game would need too belongs in ppuc's kit: say so, do not build it
into the rule.

## 5. Test

Add a test beside the game's others (`tests/`, on ppuc's `lua/sim.lua`):
start the mode, make the shots, let it time out, check the score, the
lamps and the end. Run the game's tests (`tools/test.sh` where the
repository has one).

## 6. Check

```sh
ppuc-config save <project>
ppuc-config check <project>
```

`check` must pass. Where the repository has a VPX playtest
(`tools/vpx.sh --play`), offer it; you cannot judge the feel of a mode, the
author can.

## 7. Report

What the mode does, which files changed, what the test covers and what was
not tried on a table or a machine.
