# Getting Started

The PPUC config tool makes the game a PPUC machine runs: the boards and everything wired to them,
the settings of `ppuc-pinmame`, the games with their rules and media. A project is one machine;
the games it runs are its variants.

**New to PPUC's boards?** [Hello World With One Board](17-hello-world.md) goes from an empty project
to a button that lights an LED, first without hardware, then on a real board.

## A new project

`File -> New Project` asks what you want to make, and the project starts as that:

- **A machine with its original ROM**: a machine converted to PPUC, whose ROM PinMAME runs. Its
  variant is an original ROM; set the ROM on its page and add the file on its media page.
- **A game of my own in Lua**: a custom game, its game flow (`Game Without ROM`) on.
- **From the machine's manual**: the wizard (New Game From the Manual) makes the boards, switches
  and coils from the manual's tables.
- **Open or import an existing game**: `File -> Open...`.

## The overview

A project's own entry in the tree, its name at the top, is its **overview**, shown when it opens:
the way to a game that runs, in four steps.

1. **Machine**: the platform and the boards.
2. **Wiring**: the switches, coils, flashers and LEDs on the boards.
3. **Games**: the variants, an original ROM with its ROM, a custom game with its game flow.
4. **Test run**: playing it, on the desk without boards, on the boards through a USB-RS485
   adapter, or a custom game in Visual Pinball X.

Each step says what it still lacks (no boards yet, an original ROM without its ROM) and how many
errors and warnings the checks found there; `Open` goes to the first of them, or to the step's
place. The counts are links: a click on `1 error(s)` or `6 warning(s)` lists just those in the
`Issues` panel and goes to the first; `Show All Issues` above the list lists them all again. A step
with nothing missing and no errors says `Done`.

## The tree

- `Machine` ([Machine](04-machine.md)): the platform, the displays, the sound, how the machine
  runs, the playfield, the wiring, the media, and the boards with every device on them.
- `Variants` ([Games](07-games.md)): the games, each with the pages its kind needs, its DIP
  switches and its rules ([Rules](08-rules.md)).

## What a page shows

A page shows what a game needs, in bold, and what changes how it plays. Expert settings (paths,
timings, debouncing, rendering details) and the pages an original ROM handles itself (tilt, ball
save) wait for `Show all settings`, a box on every page that has some; a setting with a value is
shown either way ([Editing](03-editing.md)). Diagnostics such as debug output and bench tests are
chosen for one run when playing, not saved in the project.

## A first ROM conversion

1. `File -> New Project`, `A machine with its original ROM`, or `From the machine's manual` to
   have the boards, switches and coils made from the manual ([New Game From the
   Manual](13-wizard.md)).
2. On `Machine`: the platform; then the boards, and on them the switches and outputs.
3. Below `Displays`: `Attached` on each DMD the machine has, and the backbox screen.
4. The variant: its ROM on its page, the ROM file and any packs on its `Media` page
   ([Media](10-media.md)).
5. `Run -> Play With ppuc-pinmame...`, then `File -> Export To USB Stick...` for the machine
   ([Project Files](02-project-files.md)).

## A first custom game

1. `File -> New Project`, `A game of my own in Lua`.
2. The machine as above, or `File -> Add Variant From...` into the project of a machine that has
   one already.
3. `Game Without ROM`: balls, players, the trough and the shooter lane.
4. Rules in Lua ([Rules](08-rules.md)), music, sounds and slides ([Media](10-media.md),
   [Slides](11-slides.md)).
5. Play it on the desk (`On the desk` in the Play dialog) or in Visual Pinball X.
