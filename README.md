# PPUC Config Tool

A desktop application to configure [PPUC](https://github.com/PPUC) machines: the IO boards, the
switches, coils, lamps and LEDs wired to them, the game's settings and its Lua rules. It replaces
the Drupal web application `config-tool`.

A game is one file, `<game>.ppuc`. Unzipped, it is a game folder `ppuc-pinmame --game` runs;
beside the game folder it holds the project the editor works on. `File -> Export...` writes
the game folder alone, for a machine or for distribution: one variant, all of them for the start
menu, or a custom game for Visual Pinball X.

**Status: before the first release (0.1.0).** What works and what does not yet is in
`docs/status.md`; the design is in `docs/DESIGN.md`.

## Building

CMake 3.20, Ninja, a C++20 compiler and Qt 6.4 or later. Qt Base, Qt Multimedia and Qt Qml (from
Qt Declarative; it runs Blockly's Lua generator) are required. Qt Linguist's tools build the
German user interface in; without them it is English only. Qt PDF is optional: with it, the
library shows a PDF.

On Debian 13 or Ubuntu 24.04:

```sh
sudo apt install build-essential cmake ninja-build libgl-dev \
  qt6-base-dev qt6-base-dev-tools qt6-tools-dev qt6-l10n-tools qt6-translations-l10n \
  qt6-multimedia-dev qt6-declarative-dev qt6-pdf-dev
```

On macOS: `brew install cmake ninja qt`.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build
```

The tests open windows; `QT_QPA_PLATFORM=offscreen` keeps them off the screen, as CI runs them.

The command line tool works without a window:

```sh
build/cli/ppuc-config import ../ppuc_games/emdemo emdemo.ppuc    # a game folder into a project
build/cli/ppuc-config export emdemo.ppuc /Volumes/USB/ppuc       # the game folder, for a machine
build/cli/ppuc-config check emdemo.ppuc                          # does libppuc accept the wiring?
build/cli/ppuc-config wiring emdemo.ppuc wiring.md                # what goes on which connector
build/cli/ppuc-config agents MyGame                               # AGENTS.md and skills for Claude Code
build/cli/ppuc-config vpx-plugin ppuc-vpx-plugin-v0.4.0-macos-arm64.zip  # PPUC's plugin into VPX
```

## Packages

CI (`.github/workflows/config-tool.yml`) builds, tests and packages the tool for Windows (MinGW,
a zip), Linux x86_64 and aarch64 (AppImages) and macOS arm64 (a zipped app bundle); a tag
`v<version>` collects them into a draft release. Each package has the command line tool
`ppuc-config` too. To make one locally, configure with `-DPPUC_CONFIG_PACKAGE=ON` and run the
script of the platform:

```sh
MACDEPLOYQT="$(brew --prefix qt)/bin/macdeployqt" packaging/package-macos.sh build out.zip
```

The Windows package can bring ppuc in a folder `ppuc/` beside the tool: ppuc-pinmame, the bus
tool and the board simulator, which the tool then finds before anything on the PATH, so Run and
the virtual machine work without installing ppuc. `PPUC_DIR` names a Windows build of ppuc for
`packaging/package-windows.sh`; CI downloads the ppuc release `PPUC_RELEASE` names in the
workflow, and leaves ppuc out while that is empty.

## License

GPL-3.0, as the rest of PPUC.
