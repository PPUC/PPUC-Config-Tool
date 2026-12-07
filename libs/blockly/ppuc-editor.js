// config-tool-qt's Blockly editor page (blockly/BlocklyPage.cpp puts it together): config-tool's
// PPUC blocks and toolbox in a workspace that fills the page, and the bridge to the window.
//
// window.ppucPage, set before: {blocks: the rule's blocks or null, rule: its ID, server: the
// tool's address when the page is open in a web browser, '' inside the tool, version: the
// version of the blocks the page was made with}.
//
// Inside the tool the window asks ppucEditor.take() for changed blocks and calls
// ppucEditor.load() when they changed in the tool (undo). In a web browser the page sends its
// changes to the tool and asks it for changes made there.
(function () {
  const page = window.ppucPage || {};
  if (!window.luaGenerator && Blockly.Lua) {
    window.luaGenerator = Blockly.Lua.luaGenerator || Blockly.Lua;
  }
  window.ppucRegisterBlocks();
  const workspace = Blockly.inject(document.getElementById('blocks'), {
    toolbox: window.ppucToolbox,
    trashcan: true,
    zoom: {controls: true, wheel: true, startScale: 1.0},
  });

  let changes = 0;
  let seen = 0;
  let last = '';
  let send = function () {};

  function state() {
    return JSON.stringify(Blockly.serialization.workspaces.save(workspace));
  }

  // The blocks as the tool has them, a JSON text or object; nothing clears the workspace. Not
  // a change of the page's own, and not for Blockly's undo.
  function load(blocks) {
    const json = typeof blocks === 'string' ? blocks : (blocks ? JSON.stringify(blocks) : '');
    if (json && json === state()) {
      return;
    }
    if (json && json !== '{}') {
      Blockly.serialization.workspaces.load(JSON.parse(json), workspace, {recordUndo: false});
    }
    else {
      workspace.clear();
    }
    workspace.clearUndo();
    seen = changes;
    last = state();
  }

  // The blocks when they changed since the last call, else ''.
  function take() {
    if (changes === seen) {
      return '';
    }
    seen = changes;
    const now = state();
    if (now === last) {
      return '';
    }
    last = now;
    return now;
  }

  function note(text) {
    const box = document.getElementById('note');
    box.textContent = text || '';
    box.style.display = text ? 'block' : 'none';
  }

  load(page.blocks);
  workspace.addChangeListener(function (event) {
    if (!event.isUiEvent) {
      changes++;
      send();
    }
  });

  window.ppucEditor = {
    load: load,
    take: take,
    state: state,
    lua: function () {
      return window.luaGenerator.workspaceToCode(workspace);
    },
    count: function () {
      return workspace.getAllBlocks(false).length;
    },
  };

  if (!page.server) {
    return;
  }
  // In a web browser: the tool serves the page and takes its changes. Another rule shown in
  // the tool, or the tool closed, and the page says so.
  let version = String(page.version);
  let timer = 0;
  const rule = encodeURIComponent(page.rule);
  function answer(response) {
    if (response.status === 409) {
      note('The tool shows another rule now: this page shows it on reload.');
      return null;
    }
    if (!response.ok) {
      note('The tool no longer edits this rule: changes here are not kept.');
      return null;
    }
    note('');
    return response.text();
  }
  function offline() {
    note('The tool is closed: changes here are not kept.');
  }
  function post() {
    const blocks = take();
    if (!blocks) {
      return;
    }
    fetch(page.server + '/blocks?rule=' + rule, {method: 'POST', body: blocks})
      .then(answer)
      .then(function (v) {
        if (v) {
          version = v;
        }
      })
      .catch(offline);
  }
  send = function () {
    clearTimeout(timer);
    timer = setTimeout(post, 300);
  };
  setInterval(function () {
    fetch(page.server + '/version?rule=' + rule)
      .then(answer)
      .then(function (v) {
        if (!v || v === version) {
          return null;
        }
        return fetch(page.server + '/blocks?rule=' + rule)
          .then(answer)
          .then(function (json) {
            if (json !== null && json !== undefined) {
              version = v;
              load(json);
            }
          });
      })
      .catch(offline);
  }, 1000);
})();
