# libppuc-check

Loads an `io-boards.yaml` with libppuc's own `PPUC::LoadConfiguration()`, the code
`ppuc-pinmame` loads it with, and says whether libppuc accepts it:

```sh
libppuc-check path/to/io-boards.yaml      # exit 0: accepted, 1: refused (the reason on stderr)
ppuc-config check game.ppuc               # generates io-boards.yaml and runs libppuc-check on it
```

`io-boards.yaml`'s schema is written down in three places with nothing shared between them:
the firmware's config topics, libppuc's validator and the exporter (see "Three-way contract" in
`ppuc/docs/STACK.md`). Running the validator itself on every generated file means the tool needs
no copy of its rules that could drift.

It is built from a libppuc checkout (`PPUC_CONFIG_LIBPPUC_DIR`, by default `../libppuc`) whose
dependencies are staged by its `platforms/<os>/<arch>/external.sh`, against exactly what libppuc
links. It is an executable of its own so that libppuc's yaml-cpp and the core's never meet in one
process. Without a staged checkout it is not built and the tests that need it are skipped.

Today it builds against whatever libppuc the checkout holds. The tool will pin libppuc by SHA,
as ppuc does (`LIBPPUC_SHA`), once it has a `platforms/` of its own.
