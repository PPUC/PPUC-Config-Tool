# Test fixtures

- `minimal-game/`: a game folder as `ppuc-pinmame --game` takes it, small enough to read in one
  go. `state/` is a machine's and must not be imported; the PNG and the ROM are stand-ins.
  Keep `io-boards.yaml` acceptable to libppuc: the `libppuc_accepts_minimal_game` test runs
  libppuc's validator on what the tool generates from it.
