# PPUC Config Tool

A desktop application to configure [PPUC](https://github.com/PPUC) machines: the IO boards, the
switches, coils, lamps and LEDs wired to them, the game's settings and its Lua rules. It replaces
the Drupal web application `config-tool`.

A game is one file, `<game>.ppuc`. Unzipped, it is a game folder `ppuc-pinmame --game` runs;
beside the game folder it holds the project the editor works on. `File -> Export Game` writes
the game folder alone, for a machine or for distribution.

**Status: early.** The design is under review (`docs/DESIGN.md`); what works and what does not
yet is in `docs/status.md`.

## Building

CMake 3.20, a C++20 compiler and Qt 6.4 or later (Qt Base):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

Team projects on GitHub sign in through a GitHub OAuth app with the device flow on; give its
client ID when configuring (`-DPPUC_CONFIG_GITHUB_CLIENT_ID=...`), or set the environment
variable of that name when running. A client ID is no secret.

The command line tool works without a window:

```sh
build/cli/ppuc-config import ../ppuc_games/emdemo emdemo.ppuc    # a game folder into a project
build/cli/ppuc-config export emdemo.ppuc /Volumes/USB/ppuc       # the game folder, for a machine
build/cli/ppuc-config check emdemo.ppuc                          # does libppuc accept the wiring?
```

## License

GPL-3.0, as the rest of PPUC.
