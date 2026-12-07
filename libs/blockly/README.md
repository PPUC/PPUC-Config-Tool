# Blockly, for rules made with config-tool's Blockly

config-tool (the Drupal frontend) lets a rule be built from blocks; the project keeps the blocks
(`<rule id>.blockly.json`) beside the rule's Lua. config-tool-qt turns the blocks into Lua the
way config-tool did, without a browser: `blockly/BlocklyLua` runs these files in Qt's JavaScript
engine (QJSEngine).

| File | What | From |
|---|---|---|
| `blockly_compressed.js`, `blocks_compressed.js`, `lua_compressed.js`, `msg/en.js` | Blockly 12.5.1 and its Lua generator, Apache-2.0 | config-tool's `web/libraries/blockly` (npm `blockly`, composer `npm-asset/blockly ^12.0`) |
| `ppuc-blocks.js` | the PPUC blocks and their Lua, GPL-3.0 as config-tool | config-tool's `web/modules/custom/ppuc_games/js/rules-editor.js` at `61a797624`, lines 2-440 |

To update: copy the four Blockly files from a config-tool checkout's `web/libraries/blockly`,
and lines 2 up to `Drupal.behaviors.ppucRulesEditor` of `rules-editor.js` into `ppuc-blocks.js`
between its wrapper lines; note the commit here and in the file's header. The tests check that
known blocks still make the Lua they made.
