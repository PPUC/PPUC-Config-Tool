# WS2812FX (vendored)

The LED effect library io-boards runs on its LED strings, built into the config tool for the LED
effect preview, so the preview runs the effect code the boards run.

- `src/`: `WS2812FX.h`, `WS2812FX.cpp`, `modes.cpp`, `modes_funcs.cpp`, `modes_esp.h` of
  https://github.com/PPUC/WS2812FX at commit 0f9924341c6597f447f6da6af903484e7a4c349e (the
  commit io-boards' `platformio.ini` pins), unchanged. MIT license, see `LICENSE`.
- `desktop/`: stand-ins for the parts of Arduino and Adafruit_NeoPixel the library uses, with a
  virtual clock (`ws2812fxSetMillis()`), taken from ColorizingDMD's
  (`third-party/WS2812FX/desktop/`).

Update `src/` together with io-boards' pin of the library.
