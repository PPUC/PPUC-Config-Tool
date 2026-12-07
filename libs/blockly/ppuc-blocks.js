// The PPUC blocks of config-tool's rules editor and their Lua: config-tool's
// web/modules/custom/ppuc_games/js/rules-editor.js (61a797624), lines 2-440, taken as they are
// so that a rule's blocks make the same Lua as config-tool made from them. Only the wrapper is
// config-tool-qt's: no Drupal, and the registration is window.ppucRegisterBlocks().
// Copy the lines again when config-tool's blocks change (README.md).
(function () {
  const COLOUR_HANDLER = 210;
  const COLOUR_PARAM = 260;
  const COLOUR_STATE = 120;
  const COLOUR_GROUP = 160;
  const COLOUR_ACTION = 20;
  const COLOUR_COMMENT = 60;

  function block(type) {
    return {kind: 'block', type};
  }

  function numberInput(name, label, fallback) {
    return {name, label, fallback, check: 'Number'};
  }

  function stringInput(name, label, fallback) {
    return {name, label, fallback, check: 'String'};
  }

  function luaOrder(generator, name) {
    const key = `ORDER_${name}`;
    return typeof generator[key] === 'number' ? generator[key] : generator.ORDER_NONE;
  }

  function luaCallOrder(generator) {
    return typeof generator.ORDER_HIGH === 'number' ? generator.ORDER_HIGH : luaOrder(generator, 'NONE');
  }

  function addHandlerBlock(Blockly, lua, type, handlerName, args, label) {
    Blockly.Blocks[type] = {
      init() {
        this.appendDummyInput().appendField(label);
        this.appendStatementInput('DO');
        this.setColour(COLOUR_HANDLER);
      },
    };
    if (lua) {
      lua.forBlock[type] = function (block, generator) {
        const body = generator.statementToCode(block, 'DO');
        return `function ppuc.${handlerName}(${args})\n${body}end\n`;
      };
    }
  }

  function addParamBlock(Blockly, lua, type, label, code, check) {
    Blockly.Blocks[type] = {
      init() {
        this.appendDummyInput().appendField(label);
        this.setOutput(true, check);
        this.setColour(COLOUR_PARAM);
      },
    };
    if (lua) {
      lua.forBlock[type] = function (block, generator) {
        return [code, luaOrder(generator, 'NONE')];
      };
    }
  }

  function addFunctionValueBlock(Blockly, lua, type, label, name, inputs, check, colour) {
    Blockly.Blocks[type] = {
      init() {
        if (inputs.length === 0) {
          this.appendDummyInput().appendField(label);
        }
        inputs.forEach((input, index) => {
          const valueInput = this.appendValueInput(input.name).setCheck(input.check);
          if (index === 0) {
            valueInput.appendField(label);
          }
          if (input.label) {
            valueInput.appendField(input.label);
          }
        });
        this.setOutput(true, check);
        this.setColour(colour);
      },
    };
    if (lua) {
      lua.forBlock[type] = function (block, generator) {
        const values = inputs.map((input) => generator.valueToCode(block, input.name, luaOrder(generator, 'NONE')) || input.fallback);
        return [`ppuc.${name}(${values.join(', ')})`, luaCallOrder(generator)];
      };
    }
  }

  function addFunctionStatementBlock(Blockly, lua, type, label, name, inputs, colour) {
    Blockly.Blocks[type] = {
      init() {
        if (inputs.length === 0) {
          this.appendDummyInput().appendField(label);
        }
        inputs.forEach((input, index) => {
          const valueInput = this.appendValueInput(input.name).setCheck(input.check);
          if (index === 0) {
            valueInput.appendField(label);
          }
          if (input.label) {
            valueInput.appendField(input.label);
          }
        });
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(colour);
      },
    };
    if (lua) {
      lua.forBlock[type] = function (block, generator) {
        const values = inputs.map((input) => generator.valueToCode(block, input.name, luaOrder(generator, 'NONE')) || input.fallback);
        return `ppuc.${name}(${values.join(', ')})\n`;
      };
    }
  }

  function addChangedNumberStateBlock(Blockly, lua, type, label, onLabel, offLabel, colour) {
    Blockly.Blocks[type] = {
      init() {
        this.appendValueInput('NUMBER')
          .setCheck('Number')
          .appendField(label);
        this.appendDummyInput()
          .appendField('and got')
          .appendField(new Blockly.FieldDropdown([
            [onLabel, '1'],
            [offLabel, '0'],
          ]), 'STATE');
        this.setOutput(true, 'Boolean');
        this.setColour(colour);
      },
    };
    if (lua) {
      lua.forBlock[type] = function (block, generator) {
        const number = generator.valueToCode(block, 'NUMBER', luaOrder(generator, 'NONE')) || '0';
        const state = block.getFieldValue('STATE') || '1';
        return [`(number == ${number} and state == ${state})`, luaOrder(generator, 'AND')];
      };
    }
  }

  function addChangedValueBlock(Blockly, lua, type, label, variableName, colour) {
    Blockly.Blocks[type] = {
      init() {
        this.appendValueInput('VALUE')
          .setCheck('Number')
          .appendField(label);
        this.setOutput(true, 'Boolean');
        this.setColour(colour);
      },
    };
    if (lua) {
      lua.forBlock[type] = function (block, generator) {
        const value = generator.valueToCode(block, 'VALUE', luaOrder(generator, 'NONE')) || '0';
        return [`(${variableName} == ${value})`, luaOrder(generator, 'RELATIONAL')];
      };
    }
  }

  function registerPpucBlocks() {
    if (!window.Blockly || window.Blockly.Blocks.ppuc_on_switch_changed) {
      return;
    }

    const Blockly = window.Blockly;
    const lua = window.luaGenerator || window.Lua || window.Blockly.Lua;

    Blockly.Blocks.ppuc_on_switch_changed = {
      init() {
        this.appendDummyInput().appendField('when switch changed');
        this.appendStatementInput('DO');
        this.setColour(COLOUR_HANDLER);
      },
    };
    Blockly.Blocks.ppuc_switch_event_matches = {
      init() {
        this.appendValueInput('NUMBER')
          .setCheck('Number')
          .appendField('changed switch has number');
        this.appendDummyInput()
          .appendField('and got')
          .appendField(new Blockly.FieldDropdown([
            ['closed', '1'],
            ['opened', '0'],
          ]), 'STATE');
        this.setOutput(true, 'Boolean');
        this.setColour(COLOUR_PARAM);
      },
    };
    Blockly.Blocks.ppuc_lamp_state = {
      init() {
        this.appendValueInput('NUMBER').setCheck('Number').appendField('lamp on');
        this.setOutput(true, 'Boolean');
        this.setColour(120);
      },
    };
    Blockly.Blocks.ppuc_pup_trigger = {
      init() {
        this.appendValueInput('SOURCE').setCheck('String').appendField('send PUP trigger');
        this.appendValueInput('ID').setCheck('Number').appendField('id');
        this.appendValueInput('VALUE').setCheck('Number').appendField('value');
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(20);
      },
    };
    // A colorization scene, not a PUP trigger. The two used to be the same
    // block because PPUC inferred a scene from any 'D' trigger in the scene
    // window; Serum now takes scenes on its own message, so a pack that wants
    // media and a scene asks for both, and one that wants only media is no
    // longer forced into a scene it never authored.
    Blockly.Blocks.ppuc_serum_scene = {
      init() {
        this.appendValueInput('ID').setCheck('Number').appendField('play Serum scene');
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(20);
      },
    };
    Blockly.Blocks.ppuc_speech = {
      init() {
        this.appendValueInput('TEXT').setCheck('String').appendField('speech');
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(20);
      },
    };
    Blockly.Blocks.ppuc_effect_trigger = {
      init() {
        this.appendValueInput('ID').setCheck(['Number', 'String']).appendField('trigger effect');
        this.appendValueInput('VALUE').setCheck('Number').appendField('value');
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(20);
      },
    };
    Blockly.Blocks.ppuc_comment = {
      init() {
        const TextField = Blockly.FieldMultilineInput || Blockly.FieldTextInput;
        this.appendDummyInput()
          .appendField('comment')
          .appendField(new TextField(''), 'TEXT');
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(COLOUR_COMMENT);
      },
    };
    Blockly.Blocks.ppuc_pulse_coil = {
      init() {
        this.appendValueInput('NUMBER').setCheck('Number').appendField('activate coil');
        this.appendValueInput('MS').setCheck('Number').appendField('ms');
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(20);
      },
    };
    Blockly.Blocks.ppuc_after = {
      init() {
        this.appendValueInput('MS').setCheck('Number').appendField('after');
        this.appendDummyInput().appendField('ms');
        this.appendStatementInput('DO').appendField('do');
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(COLOUR_ACTION);
      },
    };
    Blockly.Blocks.ppuc_cooldown = {
      init() {
        this.appendValueInput('DURATION').setCheck('Number').appendField('only once every');
        this.appendDummyInput().appendField('ms');
        this.appendValueInput('NAME').setCheck('String').appendField('for');
        this.setOutput(true, 'Boolean');
        this.setColour(COLOUR_GROUP);
      },
    };
    Blockly.Blocks.ppuc_send_switch_to_cpu = {
      init() {
        this.appendValueInput('NUMBER').setCheck('Number').appendField('send switch to CPU');
        this.appendDummyInput()
          .appendField('as')
          .appendField(new Blockly.FieldDropdown([
            ['closed', '1'],
            ['opened', '0'],
          ]), 'STATE');
        this.setPreviousStatement(true);
        this.setNextStatement(true);
        this.setColour(COLOUR_ACTION);
      },
    };

    if (!lua) {
      return;
    }

    lua.forBlock = lua.forBlock || {};
    lua.forBlock.ppuc_on_switch_changed = function (block, generator) {
      const body = generator.statementToCode(block, 'DO');
      return `function ppuc.onSwitchChanged(number, state)\n${body}end\n`;
    };
    lua.forBlock.ppuc_switch_event_matches = function (block, generator) {
      const number = generator.valueToCode(block, 'NUMBER', luaOrder(generator, 'NONE')) || '0';
      const state = block.getFieldValue('STATE') || '1';
      return [`(number == ${number} and state == ${state})`, luaOrder(generator, 'AND')];
    };
    lua.forBlock.ppuc_lamp_state = function (block, generator) {
      const number = generator.valueToCode(block, 'NUMBER', luaOrder(generator, 'NONE')) || '0';
      return [`ppuc.lampState(${number})`, luaCallOrder(generator)];
    };
    lua.forBlock.ppuc_pup_trigger = function (block, generator) {
      const source = generator.valueToCode(block, 'SOURCE', luaOrder(generator, 'NONE')) || '"P"';
      const id = generator.valueToCode(block, 'ID', luaOrder(generator, 'NONE')) || '0';
      const value = generator.valueToCode(block, 'VALUE', luaOrder(generator, 'NONE')) || '1';
      return `ppuc.pupTrigger(${source}, ${id}, ${value})\n`;
    };
    lua.forBlock.ppuc_serum_scene = function (block, generator) {
      const id = generator.valueToCode(block, 'ID', luaOrder(generator, 'NONE')) || '0';
      return `ppuc.serumScene(${id})\n`;
    };
    lua.forBlock.ppuc_speech = function (block, generator) {
      const text = generator.valueToCode(block, 'TEXT', luaOrder(generator, 'NONE')) || '""';
      return `ppuc.speech(${text})\n`;
    };
    lua.forBlock.ppuc_effect_trigger = function (block, generator) {
      const id = generator.valueToCode(block, 'ID', luaOrder(generator, 'NONE')) || '0';
      const value = generator.valueToCode(block, 'VALUE', luaOrder(generator, 'NONE')) || '1';
      return `ppuc.effectTrigger(${id}, ${value})\n`;
    };
    lua.forBlock.ppuc_comment = function (block) {
      const text = block.getFieldValue('TEXT') || '';
      if (!text.trim()) {
        return '--\n';
      }
      return text.split(/\r?\n/).map((line) => `-- ${line}`).join('\n') + '\n';
    };
    lua.forBlock.ppuc_pulse_coil = function (block, generator) {
      const number = generator.valueToCode(block, 'NUMBER', luaOrder(generator, 'NONE')) || '0';
      const ms = generator.valueToCode(block, 'MS', luaOrder(generator, 'NONE')) || '120';
      return `ppuc.pulseCoil(${number}, ${ms})\n`;
    };
    lua.forBlock.ppuc_after = function (block, generator) {
      const ms = generator.valueToCode(block, 'MS', luaOrder(generator, 'NONE')) || '0';
      const body = generator.statementToCode(block, 'DO');
      return `ppuc.after(${ms}, function()\n${body}end)\n`;
    };
    lua.forBlock.ppuc_cooldown = function (block, generator) {
      const name = generator.valueToCode(block, 'NAME', luaOrder(generator, 'NONE')) || '""';
      const duration = generator.valueToCode(block, 'DURATION', luaOrder(generator, 'NONE')) || '0';
      return [`ppuc.onlyOnceEvery(${name}, ${duration})`, luaCallOrder(generator)];
    };
    lua.forBlock.ppuc_send_switch_to_cpu = function (block, generator) {
      const number = generator.valueToCode(block, 'NUMBER', luaOrder(generator, 'NONE')) || '0';
      const state = block.getFieldValue('STATE') || '1';
      return `ppuc.sendSwitchToCpu(${number}, ${state})\n`;
    };

    addChangedNumberStateBlock(Blockly, lua, 'ppuc_lamp_event_matches', 'changed lamp has number', 'turned on', 'turned off', COLOUR_PARAM);
    addChangedNumberStateBlock(Blockly, lua, 'ppuc_coil_event_matches', 'changed coil has number', 'turned on', 'turned off', COLOUR_PARAM);
    addChangedValueBlock(Blockly, lua, 'ppuc_ball_changed_to', 'changed ball is', 'ball', COLOUR_PARAM);
    addChangedValueBlock(Blockly, lua, 'ppuc_player_changed_to', 'changed player is', 'player', COLOUR_PARAM);
    addParamBlock(Blockly, lua, 'ppuc_rules_update_running', 'rules update is running', 'true', 'Boolean');

    addHandlerBlock(Blockly, lua, 'ppuc_on_lamp_changed', 'onLampChanged', 'number, state', 'when lamp changed');
    addHandlerBlock(Blockly, lua, 'ppuc_on_coil_changed', 'onCoilChanged', 'number, state', 'when coil changed');
    addHandlerBlock(Blockly, lua, 'ppuc_on_ball_changed', 'onBallChanged', 'ball', 'when ball changed');
    addHandlerBlock(Blockly, lua, 'ppuc_on_player_changed', 'onPlayerChanged', 'player', 'when player changed');
    addHandlerBlock(Blockly, lua, 'ppuc_on_rules_update', 'onRulesUpdate', '', 'when rules update runs');

    addFunctionValueBlock(Blockly, lua, 'ppuc_switch_state', 'switch closed', 'switchState', [numberInput('NUMBER', '', '0')], 'Boolean', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_coil_state', 'coil activated', 'coilState', [numberInput('NUMBER', '', '0')], 'Boolean', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_current_ball', 'current ball', 'currentBall', [], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_current_player', 'current player', 'currentPlayer', [], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_attract_mode', 'attract mode', 'attractMode', [], 'Boolean', COLOUR_STATE);

    addFunctionValueBlock(Blockly, lua, 'ppuc_switch_group_state', 'switch group state', 'switchGroupState', [stringInput('NAME', '', '""')], 'Boolean', COLOUR_GROUP);
    addFunctionValueBlock(Blockly, lua, 'ppuc_switch_group_closing', 'switch group closing', 'switchGroupClosing', [stringInput('NAME', '', '""')], 'Boolean', COLOUR_GROUP);
    addFunctionValueBlock(Blockly, lua, 'ppuc_switch_group_opening', 'switch group opening', 'switchGroupOpening', [stringInput('NAME', '', '""')], 'Boolean', COLOUR_GROUP);
    addFunctionValueBlock(Blockly, lua, 'ppuc_state_active', 'state active', 'stateActive', [stringInput('NAME', '', '""')], 'Boolean', COLOUR_GROUP);
    addFunctionValueBlock(Blockly, lua, 'ppuc_trigger_history', 'trigger history', 'triggerHistory', [numberInput('ID', 'id', '0'), numberInput('WINDOW', 'window ms', '0')], 'Boolean', COLOUR_GROUP);
    addFunctionValueBlock(Blockly, lua, 'ppuc_trigger_sequence', 'trigger sequence', 'triggerSequence', [numberInput('WINDOW', 'window ms', '0'), numberInput('ID1', 'id 1', '0'), numberInput('ID2', 'id 2', '0'), numberInput('ID3', 'id 3', '0')], 'Boolean', COLOUR_GROUP);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_set_state', 'set state', 'setState', [stringInput('NAME', '', '""'), numberInput('DURATION', 'duration ms', '0')], COLOUR_GROUP);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_clear_state', 'clear state', 'clearState', [stringInput('NAME', '', '""')], COLOUR_GROUP);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_suppress_switch', 'suppress switch', 'suppressSwitch', [numberInput('NUMBER', 'number', '0')], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_blink_lamp', 'blink lamp', 'blinkLamp', [numberInput('NUMBER', 'number', '0'), numberInput('ON', 'on ms', '250'), numberInput('OFF', 'off ms', '250')], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_stop_blink_lamp', 'stop blink lamp', 'stopBlinkLamp', [numberInput('NUMBER', 'number', '0')], COLOUR_ACTION);
    // A file in the game folder, such as "sounds/intro.mp3". ppuc refuses a
    // path that leaves the folder.
    addFunctionStatementBlock(Blockly, lua, 'ppuc_play_sound', 'play sound', 'playSound', [stringInput('FILE', 'file', '""')], COLOUR_ACTION);

    // Ball save works under both engines, so it sits with the ordinary actions
    // rather than in the GameCore category.
    addFunctionStatementBlock(Blockly, lua, 'ppuc_ball_save', 'grant ball save', 'ballSave', [numberInput('DURATION', 'ms', '4000')], COLOUR_ACTION);

    // --- GameCore (engine: script) ---
    //
    // These emit ppuc.game.* and only exist under the ROM-less engine. A shared
    // rules file guards them with `if ppuc.game then ... end`; there is no
    // no-op stub, because a silent no-op hides a misconfigured machine.
    addHandlerBlock(Blockly, lua, 'ppuc_on_game_start', 'onGameStart', 'players', 'when a game starts');
    addHandlerBlock(Blockly, lua, 'ppuc_on_ball_start', 'onBallStart', 'player, ball', 'when a ball starts');
    addHandlerBlock(Blockly, lua, 'ppuc_on_ball_end', 'onBallEnd', 'player, ball', 'when a ball ends');
    addHandlerBlock(Blockly, lua, 'ppuc_on_bonus_count', 'onBonusCount', 'player, ball', 'when the bonus is collected');
    addHandlerBlock(Blockly, lua, 'ppuc_on_score', 'onScore', 'player, points, total', 'when points are scored');
    addHandlerBlock(Blockly, lua, 'ppuc_on_tilt_warning', 'onTiltWarning', 'player, used, remaining', 'when a tilt warning is given');
    addHandlerBlock(Blockly, lua, 'ppuc_on_tilt', 'onTilt', 'player, ball', 'when the machine tilts');
    addHandlerBlock(Blockly, lua, 'ppuc_on_ball_saved', 'onBallSaved', 'player, count', 'when a ball is saved');
    addHandlerBlock(Blockly, lua, 'ppuc_on_game_end', 'onGameEnd', 'players, highPlayer, highScore', 'when the game ends');
    addHandlerBlock(Blockly, lua, 'ppuc_on_dmd_frame', 'onDmdFrame', '', 'when the display is drawn');

    addFunctionValueBlock(Blockly, lua, 'ppuc_game_score', 'score of player', 'game.score', [numberInput('PLAYER', '', '0')], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_ball', 'current ball', 'game.ball', [], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_player', 'current player', 'game.player', [], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_players', 'player count', 'game.players', [], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_credits', 'credits', 'game.credits', [], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_in_game', 'game in progress', 'game.inGame', [], 'Boolean', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_tilted', 'player tilted', 'game.tilted', [numberInput('PLAYER', '', '0')], 'Boolean', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_get', 'player value', 'game.get', [stringInput('NAME', '', '""')], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_get_ball', 'ball value', 'game.getBall', [stringInput('NAME', '', '""')], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_switch', 'switch named', 'game.switch', [stringInput('NAME', '', '""')], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_coil', 'coil named', 'game.coil', [stringInput('NAME', '', '""')], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_game_lamp', 'lamp named', 'game.lamp', [stringInput('NAME', '', '""')], 'Number', COLOUR_STATE);

    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_add_score', 'add score', 'game.addScore', [numberInput('POINTS', 'points', '0')], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_award_extra_ball', 'award extra ball', 'game.awardExtraBall', [], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_add_credits', 'add credits', 'game.addCredits', [numberInput('COUNT', '', '1')], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_knock', 'fire the knocker', 'game.knock', [], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_bonus_done', 'bonus finished', 'game.bonusDone', [], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_end_ball', 'end the ball', 'game.endBall', [], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_set', 'set player value', 'game.set', [stringInput('NAME', '', '""'), numberInput('VALUE', 'to', '0')], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_add', 'add to player value', 'game.add', [stringInput('NAME', '', '""'), numberInput('VALUE', 'by', '1')], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_set_ball', 'set ball value', 'game.setBall', [stringInput('NAME', '', '""'), numberInput('VALUE', 'to', '0')], COLOUR_ACTION);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_game_add_ball', 'add to ball value', 'game.addBall', [stringInput('NAME', '', '""'), numberInput('VALUE', 'by', '1')], COLOUR_ACTION);

    // --- Display ---
    addFunctionValueBlock(Blockly, lua, 'ppuc_dmd_width', 'display width', 'dmd.width', [], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_dmd_height', 'display height', 'dmd.height', [], 'Number', COLOUR_STATE);
    addFunctionValueBlock(Blockly, lua, 'ppuc_dmd_text_width', 'text width', 'dmd.textWidth', [stringInput('TEXT', '', '""')], 'Number', COLOUR_STATE);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_dmd_clear', 'clear the display', 'dmd.clear', [], COLOUR_PARAM);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_dmd_text', 'draw text', 'dmd.text', [numberInput('X', 'at x', '0'), numberInput('Y', 'y', '0'), stringInput('TEXT', '', '""')], COLOUR_PARAM);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_dmd_number', 'draw number', 'dmd.number', [numberInput('X', 'at x', '0'), numberInput('Y', 'y', '0'), numberInput('VALUE', '', '0')], COLOUR_PARAM);
    addFunctionStatementBlock(Blockly, lua, 'ppuc_dmd_fill', 'fill rectangle', 'dmd.fill', [numberInput('X', 'at x', '0'), numberInput('Y', 'y', '0'), numberInput('W', 'width', '10'), numberInput('H', 'height', '10'), numberInput('LEVEL', 'level', '15')], COLOUR_PARAM);
  }

  window.ppucRegisterBlocks = registerPpucBlocks;
})();
