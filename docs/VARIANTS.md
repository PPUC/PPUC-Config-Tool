# One machine, several games: variants

Status: **design agreed (2026-12-02); steps 1 (the data model), 2 (tree and forms) and 3 (rules
by variant, effects and game rules), 4 (the export dialog) and 5 (another game as a variant)
done.**

ppuc already runs several games on one machine: `ppuc-menu` lists game folders (the original ROM
under PinMAME, a ROM-less game in Lua, a custom ROM build), and they all share the same wiring --
the menu finds its flipper and start buttons on the same board inputs in every folder
(`ppuc/src/MenuGames.h`). The config tool models that: a project is one **machine** with one or
more **variants**.

## What belongs where

**Machine** (once per project, the same for every variant):

- Boards, switches, matrices, outputs (PWM), LED strings and LEDs: board, connector, number,
  debounce, power, pulse times, fast-flip and stop switches. Coil values are safety values of the
  copper, not of a game.
- The devices' roles (start, coin, trough, shooter lane, tilt, knocker, game-on relay, ...):
  physical facts; the start menu finds its buttons through them as well.
- The platform (WPC, SYS11, ...), playfield positions, cable colors, `wiring.md`, manuals, photos.
- Board effects on outputs and LEDs, each with an optional filter "only in these variants".
- The machine's `ppuc.ini`: `[Paths] Serial`, the hardware timing of `[Runtime]` (SwitchReplyDelayUs,
  SkipBoards, firmware, HardReset, CloseCoinDoor, ...), the displays attached (`[ZeDMD]`,
  `[Pixelcade]`, ... with their `Enabled`, `[Translite]` for the backbox screen, `[Backbox]`),
  `[Audio] Rate` (the sound card), `[BenchTest]`.
- Shared files: a pool every variant takes into its game folder. A variant leaves one out
  (`excludeFiles`, `runtime::excludedFiles()`) or has its own by the same name.

**Variant** (per game):

- Kind: *Original ROM* (engine `pinmame`) or *Custom Game* (engine `script`).
- Its start menu card: `[Menu]` Title, Info, Image, Order.
- ROM only: `[Game] Rom` and AltSoundHardware, DIP switches, coil-GI mappings, the ROM, NVRAM,
  AltSound, Serum/AltColor, PUP pack, directb2s and their `[Runtime]` switches, NvramSave.
- Custom Game only: `game.yaml` with `emGame` and the kit, the scoreboard, its sounds.
- Both (maintainer, 2026-12-17): how the game sounds and waits for players, and its media.
  `[Audio]` levels, `[Paths] MusicGapMs`, `[Speech]` and `[Attract]` on its `Sound` and
  `Attract Mode` pages; the music list (`music`, written as `music/tracks.yaml`), translites and
  packs on its `Media` page; slides that name it (`variants`, as rules do). Dirty Harry and
  Trinity differ here. A project from before keeps the machine's values in every variant
  (`moveVariantIniKeys()`, `moveMusic()` on load); its files stay shared.
- Both: tilt and ball save (game design, though both engines run them), switch groups.
- Both: how the game uses the machine's displays (maintainer, 2026-12-04): which attached DMDs
  (its own `[<DMD>] Enabled = 0` over the machine's) and `[VirtualDMD]`, a virtual DMD on the
  backbox screen. The original Dirty Harry ROM shows one on the machine's LCD, with its Serum
  colorization as a pack; Trinity shows its scoreboard there instead. A project from before
  keeps the machine's `[VirtualDMD]` in every variant.
- Rules, in two groups: **effects** (Lua beside the ROM: LED shows, GI colors, PUP and Serum
  triggers, speech, interceptor) and **game rules** (a custom game's scoring, modes, bonus,
  attract). A rule may belong to several variants and is edited in one place.

## Decisions

1. **Numbers are the machine's.** One switch, coil and lamp number per device, in the ROM's
   numbering. Custom games use the same numbers, so they also run on VPX tables built for the ROM.
   The one exception (maintainer, 2026-12-16): an LED may have a lamp number of its own in some
   variants (`variantNumber`, `numberVariants`; `runtime::variantNumber()`), so that a custom
   game lights apart what the ROM drives by one lamp (Trinity's left and right jet, both lamp 84
   in Dirty Harry). Switches and coils are not renumbered per variant.
2. **Board effects stay on the devices**, for all variants, with an optional variant filter.
3. **Media are a game's** (maintainer, 2026-12-17, replacing "the machine's defaults"): the
   machine keeps a pool of shared files, each variant decides what of it to take, and adds its
   own. One copy of a file serves every game that wants it.
4. **The start menu gets one folder per variant.** "All variants" exports a games folder for
   `ppuc-menu`, one subfolder per variant with its `[Menu]` card and the same `io-boards.yaml`.
   ppuc stays as it is; a `.ppuc` holding several variants is not planned.

## Export

- Real machine, one variant: a game folder, zip or `.ppuc`, as today.
- Real machine, all variants: the games folder above.
- VPX: custom-game variants only; the game folder with `game.yaml`, rules, scoreboard and sounds,
  and the `<table>.ppuc.yaml` the plugin side-loads it with (no `io-boards.yaml` needed).

## User interface

```
Project
├─ Machine
│  ├─ Boards → switches / outputs / LED strings / matrices
│  ├─ Playfield · Wiring · Media
│  └─ Machine settings (hardware, screens, audio)
├─ Variants
│  ├─ Original (dh_lx2)   [ROM]          ROM & PinMAME · Tilt · Ball save · Effects · Menu card
│  └─ Trinity             [Custom Game]  Game definition · Game rules · Scoreboard · Sounds · Menu card
└─ Tables
```

Checks run per variant (a ROM variant needs a ROM, a custom game the start and trough roles), and
the issues name the variant. A second config-tool download can be added to a project as a variant;
the import compares its hardware with the machine's and lists every difference instead of taking
it over.

## Steps

1. Data model: a `Variant` component; Rom, DIP switches, coil-GI mappings, switch groups, the
   `game.yaml` blocks and the game's `ini` values move from the game to it. An existing project
   gets one variant from its engine on opening, so nothing is lost.
2. Tree and forms as above; checks per variant.
3. Rules assigned to variants, grouped as effects and game rules.
4. The export dialog: machine (one or all variants) or VPX.
5. Import of another config-tool download as a variant, with the hardware comparison.
