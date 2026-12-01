# Working status

Decisions in force, what works, known gaps. `docs/DESIGN.md` is the design under review; what
changed when, and why, is in the git history.

## Decisions in force (maintainer, 2026-12-01)

- A new project format of our own; default_content_deploy is imported, not kept.
- The project is one zip. Its runtime part is a game folder ppuc-pinmame can run; an export for
  distribution has no project data and no history.
- ColorizingDMD's team feature is to be adopted.
- Commit on `main` until the first release; no pushes, no GitHub repository yet.

Everything else in `docs/DESIGN.md` waits for review, its open questions in particular.

## What works

- `core/`: the value tree, YAML/JSON/INI, zip with entries copied without unpacking them.
- Components with UUIDs, revisions stamped on save by content hash, references by UUID: boards,
  switches, outputs and their effects, LED strings with their LEDs and effects, switch and lamp
  matrices with their switches and lamps, DIP switches, rules. Switch groups, coil-GI mappings
  and mechs stay fields of the game, as they were in config-tool.
- game.yaml's blocks are kept as they are, with the switches and coils they name as references
  (`runtime::gameBlockReferences()`); lamps stay numbers.
- The runtime part: `io-boards.yaml` (unknown keys kept, disabled devices left out,
  `pollEvents` derived when not set), `game.yaml` and `ppuc.ini` as stored, `rules/*.lua`.
- Import of a game folder, plain or zipped (config-tool's archive layout too).
- Import of config-tool's default_content_deploy export (`core/import/`): the game is chosen,
  references are followed from it, Drupal UUIDs are kept, the 120 site terms are built in,
  roles become `game.yaml` references, ppuc settings become `ppuc.ini` with the exporter's
  defaults, inlined ROMs, translites, colorizations and music become assets. Checked against
  Flash's archive export (DESIGN §4.5); flash, t2 and tmwrp import.
- The project file: save, open, notice of runtime files edited outside the tool, refusal of a
  newer format; export to a folder or a zip.
- `ppuc-config` (`info`, `import`, `export`, `check`) and `libppuc-check`.
- Round trips of emdemo, Time Warp's exported `io-boards.yaml` and Trinity's `config/` agree with
  the files; libppuc accepts what is generated for the fixture, emdemo and Time Warp.
- Teams (`core/team/`, `app/team/`), after ColorizingDMD's: team state and base copies in the
  project file, change packages (`.ppucchanges`), merge plans with conflicts per component,
  claims and reservations, the history; shared through a GitHub repository (`GitHubRemote`,
  device-flow sign-in, invitations) or a folder (`FolderRemote`). The steps wait for each answer
  in a local event loop; the background claims sync waits for a running step.
- Editing: core edit commands with undo (`core/edit/`), the field schema (`model/Schema.h`), the
  checks (`core/validate/`), and a window with a form per component, add and delete from the
  tree, undo and redo, and an Issues panel.

## Interim, to be replaced

- **ppuc.ini** is stored as read, or as config-tool's exporter wrote it (every key, its defaults);
  the importer keeps its own copy of the exporter's keys and defaults.
- **Editing gaps.** LED string segments, effect colors and triggers, `game.yaml`'s `names` and
  keys ppuc may add later are shown under Other fields or kept unseen. Switch groups keep switch
  numbers rather than references. No copy and paste of parts. Undo labels, the labels of
  `game.yaml` keys and the `ppuc.ini` descriptions are English.
- **ppuc.ini keys** come from ppuc's reference (`examples/ppuc-pinmame.ini`) through
  `tools/generate-ini-keys.py`. It lists every key ppuc reads (ppuc 025a7cb), so the
  generator's SUPPLEMENT is empty; a key ppuc reads but does not document goes there until
  it does.
- **Assets** of a zipped game folder below a folder of the zip are unpacked into memory when
  saved; copying them as they are needs the entry renamed in miniz.
- **libppuc-check** builds against whatever `../libppuc` holds; the tool will pin libppuc by SHA
  once it has a `platforms/` of its own.

## Teams: what is still missing

- **The GitHub OAuth app** the tool signs in through: the maintainer creates it (device flow
  on); its client ID goes into the build as `PPUC_CONFIG_GITHUB_CLIENT_ID`. Until then sign-in
  says it has none. GitHub is tested against `tests/FakeGitHub.h` only, not the real service.
- The token is kept in the settings in the clear, as ColorizingDMD keeps it.
- A member working on several computers, breaking a stuck lock, packages over 20 MB as files,
  avatars, the team side panel.
- Assets are not shared; a merge cannot be undone.
- The code is adapted from ColorizingDMD's `core/team` and `app/team`, not shared with it
  (DESIGN open question 4).

## Not started

- From config-tool's content: slides, music titles and credits (`tracks.yaml`), AltSound and PUP
  packs, manuals and location images (the project has no place for media outside the game
  folder yet), its archive (`.tar.gz`) without unpacking it first. Each is reported on import.
- `wiring.md`.
- Blockly, the wizard.
- Translations (the texts go through `tr()`), the handbook in the app (`Help -> Handbook`), icons.
- CI (`.github/workflows`) and the packaging scripts; nothing has been built on Windows or Linux.
