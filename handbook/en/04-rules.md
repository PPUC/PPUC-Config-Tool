# Rules

A rule is Lua that `ppuc-pinmame` loads from the game folder's `rules/`, in the order of their
`Order` field. All rules of a game run in one Lua state: what one rule puts on the `ppuc` table,
the others can call. A disabled rule, or one without Lua, is not written to the game folder.

Select a rule in the tree; its Lua is edited below its fields.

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

## Rules from config-tool's Blockly

A rule built with Blockly in config-tool keeps its blocks in the project, but the editor shows
and edits its Lua only. A change of the Lua does not reach the blocks.
