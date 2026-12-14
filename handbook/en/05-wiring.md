# Wiring

`File -> Wiring (wiring.md)...` shows the machine's wiring as someone builds it: per board,
what goes on which connector. `Save As...` saves it as `wiring.md`, a Markdown file to print or
to keep beside the machine's documents. The command line writes the same:
`ppuc-config wiring <project> wiring.md`.

It is written from `io-boards.yaml` as the tool generates it, so it lists exactly the devices
the boards are configured for, no more and no fewer. Disabled devices are not in it.

- **Bus:** every board with its address, the board number.
- **Per board:** its type and address, with the DIP switch marked ADDRESS as it must be set
  (switches 1 to 4, ON or OFF; see [Editing](03-editing.md)), or why the number cannot be
  set; the switches, outputs, LED strings and matrices on it; and the connectors nothing uses
  ("Free ports").
- **Connectors**, not GPIOs: the numbers printed on the board (on an IO_16_8_1 1-16 for the
  inputs, 17-24 for the outputs, 25 for the LED string). A device on a GPIO the board has no
  connector for is marked **not on a port of this board**.
- **Matrices:** which connectors carry the columns and rows, and for each switch or lamp its
  column, row and position. A position beyond the board's lines is marked.
- **LED strings:** every position of the string, counted from 1, as many as its `Number of LEDs`: the
  LED there with its number and role, or `segment <n>` where only a segment covers it, or
  `not used`. A free position is listed too, so the table is the string as it is wired.
- **Cable colors:** enter them on a switch, an output or a matrix switch, each wire in a field of
  its own: a switch's `Wire to the input` and `Wire to ground`, an output's `Wire to power (+)`
  (the supply side, where a coil's diode has its band) and `Wire to ground (driver)` (a WPC
  manual's DRIVE WIRE), a matrix switch's `Wire to the row` and `Wire to the column`; as the
  manual writes them, base color first (Gry-Yel). They are config-tool's cable color 1 and 2. A
  table gets wire columns as soon as one of its devices has a color. In `Summaries`, select many
  devices to give them their colors at once (the column takes both, separated by a comma).

A board without a type is shown as an IO_16_8_1, as libppuc reads it, and says so.
