# Wiring

`File -> Wiring (wiring.md)...` shows the machine's wiring as someone builds it: per board,
what goes on which connector. `Save As...` saves it as `wiring.md`, a Markdown file to print or
to keep beside the machine's documents. The command line writes the same:
`ppuc-config wiring <project> wiring.md`.

It is written from `io-boards.yaml` as the tool generates it, so it lists exactly the devices
the boards are configured for, no more and no fewer. Disabled devices are not in it.

- **Bus:** every board with its address (the board number) and the selector value to set.
- **Per board:** its type and address; the switches, outputs, LED strings and matrices on it;
  and the connectors nothing uses ("Free ports").
- **Connectors**, not GPIOs: the numbers printed on the board (on an IO_16_8_1 1-16 for the
  inputs, 17-24 for the outputs, 25 for the LED string). A device on a GPIO the board has no
  connector for is marked **not on a port of this board**.
- **Matrices:** which connectors carry the columns and rows, and for each switch or lamp its
  column, row and position. A position beyond the board's lines is marked.
- **LED strings:** each LED's position on the string, its number and role.
- **Cable colors:** enter them on a switch, an output or a matrix switch (`Cable colors`, two
  words separated by a comma: a switch's input and ground, an output's driver (-) and supply
  (+), a matrix switch's column and row). A table gets wire columns as soon as one of its
  devices has a color. In `Tables`, select many devices to give them their colors at once.

A board without a type is shown as an IO_16_8_1, as libppuc reads it, and says so.
