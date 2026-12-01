# Test fixtures

- `minimal-game/`: a game folder as `ppuc-pinmame --game` takes it, small enough to read in one
  go. `state/` is a machine's and must not be imported; the PNG and the ROM are stand-ins.
  Keep `io-boards.yaml` acceptable to libppuc: the `libppuc_accepts_minimal_game` test runs
  libppuc's validator on what the tool generates from it.
- `content-game/`: a config-tool content export (default_content_deploy) made by hand: a game with
  a board, switches with roles, an unpublished switch, a flipper with its fast-flip and stop
  switches, a switch matrix on a second board, an RGBW LED string, a rule, ppuc settings and a
  ROM whose bytes are inlined as config-tool inlines them; another game's board leaked in, as
  config-tool's exports did; and one field from an older schema (`field_trigger`) that the import
  has to report. Term UUIDs are config-tool's own (`core/import/DrupalTerms.cpp`).
