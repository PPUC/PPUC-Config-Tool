// The toolbox of config-tool's rules editor, for the Blockly editor page (blockly/BlocklyPage):
// web/modules/custom/ppuc_games/js/rules-editor.js (61a797624), lines 479-622, taken as they
// are. Only the wrapper is config-tool-qt's. Copy the lines again when config-tool's toolbox
// changes (README.md).
(function () {
  function block(type) {
    return {kind: 'block', type};
  }

  const toolbox = {
    kind: 'categoryToolbox',
    contents: [
      {
        kind: 'category',
        name: 'Logic',
        contents: [
          {kind: 'block', type: 'controls_if'},
          {kind: 'block', type: 'logic_compare'},
          {kind: 'block', type: 'logic_operation'},
          {kind: 'block', type: 'logic_negate'},
        ],
      },
      {
        kind: 'category',
        name: 'Values',
        contents: [
          {kind: 'block', type: 'math_number'},
          {kind: 'block', type: 'text'},
        ],
      },
      {
        kind: 'category',
        name: 'Handlers',
        contents: [
          block('ppuc_on_switch_changed'),
          block('ppuc_on_lamp_changed'),
          block('ppuc_on_coil_changed'),
          block('ppuc_on_ball_changed'),
          block('ppuc_on_player_changed'),
          block('ppuc_on_rules_update'),
        ],
      },
      {
        kind: 'category',
        name: 'Handler values',
        contents: [
          block('ppuc_switch_event_matches'),
          block('ppuc_lamp_event_matches'),
          block('ppuc_coil_event_matches'),
          block('ppuc_ball_changed_to'),
          block('ppuc_player_changed_to'),
          block('ppuc_rules_update_running'),
        ],
      },
      {
        kind: 'category',
        name: 'States',
        contents: [
          block('ppuc_switch_state'),
          block('ppuc_lamp_state'),
          block('ppuc_coil_state'),
          block('ppuc_current_ball'),
          block('ppuc_current_player'),
          block('ppuc_attract_mode'),
        ],
      },
      {
        kind: 'category',
        name: 'Groups and history',
        contents: [
          block('ppuc_switch_group_state'),
          block('ppuc_switch_group_closing'),
          block('ppuc_switch_group_opening'),
          block('ppuc_set_state'),
          block('ppuc_clear_state'),
          block('ppuc_state_active'),
          block('ppuc_trigger_history'),
          block('ppuc_trigger_sequence'),
          block('ppuc_cooldown'),
        ],
      },
      {
        kind: 'category',
        name: 'Actions',
        contents: [
          block('ppuc_comment'),
          block('ppuc_pup_trigger'),
          block('ppuc_serum_scene'),
          block('ppuc_speech'),
          block('ppuc_play_sound'),
          block('ppuc_effect_trigger'),
          block('ppuc_after'),
          block('ppuc_suppress_switch'),
          block('ppuc_send_switch_to_cpu'),
          block('ppuc_pulse_coil'),
          block('ppuc_blink_lamp'),
          block('ppuc_stop_blink_lamp'),
          block('ppuc_ball_save'),
        ],
      },
      {
        kind: 'category',
        name: 'Game (ROM-less)',
        contents: [
          block('ppuc_on_game_start'),
          block('ppuc_on_ball_start'),
          block('ppuc_on_ball_end'),
          block('ppuc_on_bonus_count'),
          block('ppuc_on_score'),
          block('ppuc_on_tilt_warning'),
          block('ppuc_on_tilt'),
          block('ppuc_on_ball_saved'),
          block('ppuc_on_game_end'),
          block('ppuc_game_add_score'),
          block('ppuc_game_award_extra_ball'),
          block('ppuc_game_add_credits'),
          block('ppuc_game_knock'),
          block('ppuc_game_bonus_done'),
          block('ppuc_game_end_ball'),
          block('ppuc_game_score'),
          block('ppuc_game_ball'),
          block('ppuc_game_player'),
          block('ppuc_game_players'),
          block('ppuc_game_credits'),
          block('ppuc_game_in_game'),
          block('ppuc_game_tilted'),
          block('ppuc_game_set'),
          block('ppuc_game_add'),
          block('ppuc_game_get'),
          block('ppuc_game_set_ball'),
          block('ppuc_game_add_ball'),
          block('ppuc_game_get_ball'),
          block('ppuc_game_switch'),
          block('ppuc_game_coil'),
          block('ppuc_game_lamp'),
        ],
      },
      {
        kind: 'category',
        name: 'Display',
        contents: [
          block('ppuc_on_dmd_frame'),
          block('ppuc_dmd_clear'),
          block('ppuc_dmd_text'),
          block('ppuc_dmd_number'),
          block('ppuc_dmd_fill'),
          block('ppuc_dmd_width'),
          block('ppuc_dmd_height'),
          block('ppuc_dmd_text_width'),
        ],
      },
    ],
  };

  window.ppucToolbox = toolbox;
})();
