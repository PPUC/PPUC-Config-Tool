---
name: fill-gaps-from-sources
description: Compare a PPUC Lua game with what the original manual, rule sheets, strategy guides and players' tips of its machine describe, list what the Lua does not do yet or does differently, and add what the author chooses. Use after a ROM was reverse engineered, or when someone asks what the Lua game is missing.
---

# Fill the gaps the sources show

Reverse engineering finds what the ROM's code does, not always what it is
for, and it misses what it never traced. Rule sheets and players' tips name
the modes, awards, values and easter eggs players know. Read the project's
AGENTS.md first.

## 1. The sources

The project lists them on the machine's page *Manual and Sources*
(`project/game.json`, field `sources`): each with its tag (`M1`, `R1` …),
a link, a file in `project/media/manuals/` or a file of this computer (a
`file:` link), and a note on how far to trust it and as of when. Read every
one: fetch the web pages, open the files. Too few? Search for the machine's
rule sheet (PAPA, Pinball Primer, IPDB), strategy guides and cheat sheets,
show the author what you found and add the ones they want to the project
(in config-tool-qt, or the `sources` field followed by `ppuc-config save`).

## 2. What they describe

One list, by feature: each mode, award, multiball, skill shot, extra ball,
special, wizard mode, easter egg and adjustment the sources name, with its
values and the tags that say so. Sources disagree; keep each value with
its tag. A rule sheet older than the ROM may describe an earlier ROM.

## 3. Against the Lua

For each feature: is it in the variant's rules (`project/rules/*.lua`), in
the player's handbook, in wpc-re's specs (`games/<rom>/specs/*.md`)? A
table for the author:

| Feature | Sources | In the Lua | Values agree | Note |

Where the ROM was analysed, its code decides: a value the sources give
otherwise is checked in the ROM (wpc-re: labels, a scenario, the trace)
before the Lua changes. Where the ROM cannot say, mark the source's value
as the source's.

## 4. The author chooses

Show the table, the missing features first. Build what the author picks the
way the `add-mode` skill builds a mode: the player's handbook first, then
the rule, a test, `ppuc-config check`. A rule's header comment cites the
tags it follows. A difference kept on purpose goes into the author's
handbook with its reason.

## 5. What stays open

What no source or ROM trace settles goes into GAPS.md, with the tags that
disagree.
