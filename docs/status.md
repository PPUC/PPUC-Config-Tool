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
- Components with UUIDs, revisions stamped on save by content hash, references by UUID.
- The runtime part: `io-boards.yaml` (unknown keys kept, disabled devices left out,
  `pollEvents` derived when not set), `game.yaml` and `ppuc.ini` as stored, `rules/*.lua`.
- Import of a game folder, plain or zipped (config-tool's archive layout too).
- The project file: save, open, notice of runtime files edited outside the tool, refusal of a
  newer format; export to a folder or a zip.
- `ppuc-config` (`info`, `import`, `export`, `check`) and `libppuc-check`.
- Round trips of emdemo, Time Warp's exported `io-boards.yaml` and Trinity's `config/` agree with
  the files; libppuc accepts what is generated for the fixture, emdemo and Time Warp.
- A window that opens, imports, edits scalar fields as text, saves and exports.

## Interim, to be replaced

- **Kinds.** LEDs and effects are still part of their LED string or output, and the matrices, DIP
  switches, switch groups, coil-GI mappings and mechs part of the game component (as the
  runtime keys them). They become components of their own, as config-tool's nodes were.
- **game.yaml and ppuc.ini** are stored as read. Roles on devices, the derivation of `game.yaml`
  from them, and the table of INI keys with their defaults are MVP work (DESIGN §8).
- **Editing** is a field table without undo. Editors per kind, the core's edit commands with
  undo, and validation in the window follow.
- **Assets** of a zipped game folder below a folder of the zip are unpacked into memory when
  saved; copying them as they are needs the entry renamed in miniz.
- **libppuc-check** builds against whatever `../libppuc` holds; the tool will pin libppuc by SHA
  once it has a `platforms/` of its own.

## Not started

- default_content_deploy import, `wiring.md`, slides, music `tracks.yaml`, AltSound/PUP import.
- Teams, Blockly, the wizard.
- Translations, the handbook in the app (`Help -> Handbook`), icons.
- CI (`.github/workflows`) and the packaging scripts; nothing has been built on Windows or Linux.
