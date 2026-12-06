# AGENTS.md

Guidance for coding agents working on the PPUC config tool, the Qt desktop application that
replaces the Drupal `config-tool`. Its structure follows ColorizingDMD (PPUC's Serum editor):
read `docs/DESIGN.md` for why, and `docs/status.md` for where things stand.

## Layout

- `core/`: the game model and everything without a user interface. No Qt.
  - `text/`: `Message`, a text for people as an English pattern with its arguments: kept beside
    the English string, translated by the window (translations/README.md).
  - `value/`: `Value`, the format-neutral tree every file is read into (ordered maps, scalars
    with their text). Keys the tool does not know are kept in it.
  - `io/`: YAML (yaml-cpp, private to the core), JSON, INI, zip (miniz), UTF-8 paths.
  - `model/`: `Game` and its `Component`s (a UUID, change information, fields), board types.
    `LuaApi.cpp` is ppuc's Lua API by hand; when ppuc registers a new function or handler, the
    Lua test names it, and it is added there with its parameters from ppuc's docs.
  - `validate/`: the checks, the rules' Lua among them (`LuaCheck`, Lua private to the core).
  - `wizard/`: config-tool's new game wizard (Wizard/*.php), ported: the prompt, the JSON parser,
    the platform numbers and defaults, the hardware allocator and the game builder. The prompt is
    built from the parser's constants; keep them together.
  - `runtime/`: the runtime part (the game folder ppuc runs) generated from the components, and
    the import of a game folder.
  - `project/`: the project file (`.ppuc`), its save, open and the export for distribution.
    `ProjectFile.h` documents the layout; change it there when the layout changes.
- `app/`: the Qt widgets (`MainWindow`, `ComponentEditor`, the rules editor `LuaEditor`).
- `cli/`: `ppuc-config` (`info`, `import`, `export`, `check`), the core without a window.
- `tools/libppuc-check/`: libppuc's validator as an executable of its own (its `README.md`).
- `tests/`: `ppuc_config_tests` (core) and `ppuc_config_widget_tests` (widgets, offscreen), plain
  executables with `run…Tests()` functions; `fixtures/` (its `README.md`).
- `translations/`: the user interface's translations (Qt Linguist; its `README.md`). A text the
  user sees goes through `tr()`; after changing texts, `cmake --build build --target
  update_translations` and translate the new ones.
- `handbook/<language>/`: the user handbook, one Markdown file per chapter, built into the app
  (`Help -> Handbook`, in the language of the user interface, English where a chapter is
  missing). `en` is the original and `de` its translation: a change to a chapter changes both,
  and the widget tests check that every language has every chapter. A new chapter is found by
  its file name (NN-name.md, in order), its title is its first heading, and links between
  chapters are relative (`08-rules.md`). `MainWindow::contextChapter()` says which chapter F1
  opens for what is shown. Menu and field names in the German chapters are the German UI's
  (translations/configtool_de.ts).
- `packaging/`: `package-<macos|linux|windows>.sh`, the bundle and desktop metadata, the icon
  (`packaging/icon/configtool-1024.png`, the PPUC logo `packaging/icon/ppuc-logo.png` as a
  rounded square on macOS's grid, 824 px on 1024; `app/icons/`, the `.icns` and `.ico` are made
  from it with ImageMagick and iconutil). `.github/workflows/config-tool.yml` runs them in CI, after ColorizingDMD's.
- `THIRD-PARTY-NOTICES.md`: what the packages contain of others. A new dependency in a package
  is added there in the same change.
- `docs/DESIGN.md`: the design under review. `docs/status.md`: decisions in force, state, gaps.

## Build and test

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_COMPILE_WARNING_AS_ERROR=ON \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"      # where Qt 6 is not found by itself
cmake --build build
ctest --test-dir build --output-on-failure
```

- C++20, CMake 3.20, Qt 6.4 or later: Qt Base (Widgets) and Qt Multimedia; Qt PDF (PdfWidgets)
  is optional and only previews PDFs. Homebrew's `qt` lacks Qt PDF's include folders: add
  `-DQt6PdfWidgets_DIR=$(brew --prefix qtwebengine)/lib/cmake/Qt6PdfWidgets
  -DQt6Pdf_DIR=$(brew --prefix qtwebengine)/lib/cmake/Qt6Pdf`, else the build leaves it out.
  The core does not use Qt.
- yaml-cpp is fetched at the commit libppuc pins, miniz at a release, Lua at ppuc's
  `LUA_VERSION` (`cmake/`); set `PPUC_CONFIG_YAML_CPP_DIR` / `PPUC_CONFIG_MINIZ_DIR` /
  `PPUC_CONFIG_LUA_DIR` to build offline.
- `libs/WS2812FX/` vendors WS2812FX at the commit io-boards' `platformio.ini` pins (for the LED
  effect preview), with desktop stand-ins for Arduino and Adafruit_NeoPixel. When io-boards moves
  its pin, copy the five `src/` files of that commit there (README.md says which).
- `libppuc-check` and its tests are built when `../libppuc` (or `PPUC_CONFIG_LIBPPUC_DIR`) has its
  dependencies staged. The workspace games (`../ppuc_games`, `../trinity`) are tested when they
  are checked out beside this repository, and skipped otherwise.
- Build with warnings as errors: a warning that only scrolls by locally fails CI.

## Rules

- **The runtime part is generated, never the truth.** Opening a `.ppuc` reads `project/`; the
  game folder beside it is written from the components on every save. A game folder without
  `project/` is imported.
- **Generated files must be what the machine accepts.** Anything that changes what is generated
  gets a test that runs `libppuc-check` on it, or a reason why libppuc does not see it.
- **The three-way contract** (firmware config topics, libppuc's validator, the generator; see
  `ppuc/docs/STACK.md`) includes this repository in place of config-tool's `GamesController.php`.
  A key added to `io-boards.yaml` or `game.yaml` is added here too.
- **Nothing is dropped silently.** Keys the tool does not know are kept; what an import cannot
  carry over is reported.
- Components keep their UUID for life; references between them are UUIDs, never numbers.
- New project data is a field or an entry a reader can skip; raise `kProjectFormatVersion` only
  when an older reader would get it wrong.

## Every change

- Tests for the behaviour, failing without the fix.
- The handbook chapter in `handbook/en/` for every user-visible change.
- A line in `CHANGELOG.md` under *Next version*.
- `docs/status.md` when a decision, an open question or a known gap changes.
- User-interface text through `tr()`.

## Conventions

- Match the surrounding code; comments say what and why, in full sentences; lines within 100
  columns.
- Commit in small steps with a message that says what changed and why. No AI co-author
  trailers.
- Keep repository text technical.
