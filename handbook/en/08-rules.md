# Rules

A rule is Lua that `ppuc-pinmame` loads from the game folder's `rules/`, in the order of their
`Order` field. All rules of a game run in one Lua state: what one rule puts on the `ppuc` table,
the others can call. A disabled rule, or one without Lua, is not written to the game folder.

Select a rule in the tree: the page is its Lua, at full height. The rule's fields (title, order,
kind, variants, description) are in a sidebar on the right. `Details` above it closes and opens
it; closed, the bar sums the rule up instead ("Order 600 · game rule · Trinity"). Drag its edge to
make it wider. The tool keeps both, for every rule and the next start.

## Effects and game rules

Rules are under the variants they run in ([Games](07-games.md)), in two groups:

- **Effects** run beside the game, the original ROM's or a custom game's: LED shows, GI colors,
  PUP and Serum triggers, speech, the interceptor. Every variant has them.
- **Game Rules** are a custom game's own: scoring, modes, bonus, attract. Only a custom game has
  them, and they run only where the script engine does.

`Kind` says which a rule is, `Variants` which variants it is in; none checked means all of them,
and such a rule is under every variant. `Add Rule` in the menu of a variant's group adds a rule of
that kind to that variant. A game rule with no custom game to run in is listed under `Rules` at the
top. Rules from before variants get their kind on opening: a custom game's are game rules, a ROM
game's effects.

## Writing Lua

- **Colors** mark Lua's words, strings, comments, numbers and ppuc's own functions and handlers.
  A function on the `ppuc` table that is not ppuc's stays plain.
- **Completion** opens while you type a name of three letters or more, or `ppuc.`, and with
  Ctrl+Space at any time. It offers
  - ppuc's functions, with what they take: `ppuc.pulseCoil(number, durationMs)`;
  - ppuc's handlers, inserted as a skeleton: `function ppuc.onSwitchChanged(number, state)`
    and its `end`;
  - Lua's words and the parts of Lua that ppuc opens (`string`, `table`, `math`, `pairs`, ...);
  - the game's switches, coils, lamps and LEDs by name: type `sling` and choose
    `switch 12  Left Slingshot`, and `12` is inserted.
- **Add Handler** inserts the skeleton of a handler at the end of the rule, or goes to it when
  the rule has it already.
- The line **below the text** says what the function at the cursor takes and does, and what the
  checks found on the cursor's line.
- Return keeps the indentation and indents after `then`, `do`, `else`, `repeat` and a function's
  parameters; Tab inserts two spaces.

### lua-language-server

With [lua-language-server](https://luals.github.io) installed (`brew install
lua-language-server` on macOS), the editor knows more about the Lua than its own checks do:

- **Warnings** of the server are marked in the margin beside the checks' marks, and the line
  below the text says them: a name that is not defined anywhere, a variable not used, a call
  with too few arguments.
- **Hover** over a name: the tool tip says what it is, its parameters and its description.
- **F12**, or Ctrl+click (Cmd+click on macOS), goes to where the name under the cursor is
  defined, also in another rule: that rule opens at the line. A name defined in ppuc's API or
  in the game kit, which the project does not hold, is answered with a note naming the file
  and the line.

The server sees every rule of the variant the shown rule runs in, as ppuc loads them into one
Lua state, a definition file of ppuc's API, and for a custom game on PPUC's game kit (`kit: true`)
the kit beside the `ppuc-pinmame` of Settings -> Run. The tool keeps these files in its own data
folder; the project is not changed. `Settings -> Run -> lua-language-server` names the program
when it is not on the PATH or from Homebrew. Without it, the editor works as before.

`ppuc.game.*` and `ppuc.dmd.*` exist only under `engine: script` (a game without a ROM). A rule
shared with a ROM game tests for them: `if ppuc.game then ... end`.

## Checks

Every change is checked at once, with the Lua ppuc runs (5.5). The marks in front of the line
numbers and the Issues panel show

- **errors**: Lua that does not compile, at its line. ppuc would refuse to load the rule.
- **warnings**:
  - a call of a function ppuc does not have (`ppuc.pulseColi`), unless another rule of the
    game defines it;
  - a handler ppuc never calls (`function ppuc.onSwichChanged`);
  - a switch, coil or lamp number written as a number that the game does not have:
    `ppuc.pulseCoil(98, 20)` when no output is coil 98. Checked for `switchState`,
    `suppressSwitch`, `sendSwitchToCpu`, `isButtonSwitch`, `excludeFromSwitchReport`,
    `pulseCoil`, `setCoil`, `ppuc.game.fastFlip`, `blinkLamp`, `stopBlinkLamp` and
    `setLampColor`. A number in a variable is not checked.

Double-click an issue to go to its line. The rule is not run: what it does at the machine is
still tried at the machine, or with `ppuc-pinmame --bench-play`.

`ppuc-config info <game>` prints the same checks.

## Rules on the Playfield

`Run -> Rules on the Playfield...` shows what a custom game's rules do, without a machine and
without a table.

- **On the left** are the modes of the variant in their groups, and its shots.
- **In the middle** is the playfield. Choose a mode, and it starts in ppuc's simulator:
  - the lamps it lights, in their colors, blinking as on the machine;
  - in blue, the switches of the shots it waits for;
  - smaller, the lamps other rules light meanwhile (`Only this mode's lamps` hides them).
- **On the right** are the mode's texts, its shots and values, and its Lua. `Edit Rule` opens the
  rule in the main window.

The window follows the project: keep it open beside the rules editor, and a mode starts again a
moment after you changed it. `Start Again` does the same by hand, `Pause` stops the time. What Lua
says against the rules is listed at the bottom; a double-click opens the rule.

What it needs:

- **A variant with Lua rules** (`engine: script`). A ROM game's lamps are the ROM's.
- **PPUC's game kit**, from the `ppuc-pinmame` of Settings -> Run. Without the kit there is no list
  of modes, only the attract mode and the start of a game.
- **Places on the playfield** for switches and lamps, and a picture: see
  [Playfield](06-playfield.md).

Some modes do not start at the beginning of a game, because they need something the game has to
reach first. For these the window shows the shots they wait for.

No ball rolls here, and a mode's shots cannot be made. To play the rules, use
`Run -> Play In Visual Pinball X...` with the PPUC plugin. GI strings are not drawn.

## Rules built with blocks (Blockly)

A rule built with blocks (Blockly, as in config-tool) keeps its blocks in the project, and its Lua
is what the blocks make. Its page has two tabs: `Blocks`, the blocks editor with config-tool's
blocks and toolbox, and `Lua`, the Lua they make, only to read. A new rule is built with blocks
with `Add Rule With Blocks` in the menu of the rules in the tree, or with `Build With Blocks` on
the page of a Lua rule whose Lua is still empty. Every change of the blocks makes
the Lua again and is one step to undo; blocks changed one after the other within a second and a
half are one step.

On macOS the blocks editor is in the window (Qt WebView, on the system's WebKit). On Windows and
Linux, `Edit the Blocks in the Browser` opens it in your web browser: the tool serves the page
on your computer only (127.0.0.1, under a key of its own) and takes every change at once, and an
undo in the tool reaches the page. Keep the tool open while you edit; when it shows another rule,
or the rule is no longer built with blocks, the page says so and its changes are not kept. The
environment variable `PPUC_CONFIG_BLOCKS_IN_BROWSER=1` uses the browser on macOS too.

The tool also checks the Lua: a Lua changed since (by hand, by a script) is a warning in Issues,
and the rule's page offers `Lua From the Blocks` (the change goes, as it does at the next change
of the blocks) or `Make It a Lua Rule` (the blocks stay in the project but make nothing). A Lua
rule whose blocks are kept offers `Back to the Blocks`.

`ppuc-config blockly <project>` lists the Blockly rules and whether their Lua is their blocks';
with `--write` it makes the Lua of those that differ from their blocks again and saves.
