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
- **An IO_16_8_1's matrix timing:** on the switch matrix, `Strobe time (µs)` and `Read delay
  (µs)` (expert fields).
  - **Strobe time**: how long each column is strobed, 20 to 5000 µs. Empty: 250 µs.
  - **Read delay**: when in the strobe the rows are read, at most three quarters of it. Empty:
    100 µs.
  - A scan of four columns takes five strobes, and a switch is reported after two equal scans:
    2.5 ms with the defaults.
  - Longer values help long or slow matrix wiring. Firmware before 0.5.13 strobes for 160 ns and
    ignores them; an IO_16x8_matrix has its own clock and refuses them.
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

## The RS485 bus

The boards hang on one RS485 cable, one after the other. Which jumpers close the bus's ends is
the tool's to say, once it knows the cable's order and what starts it. These are fields of the
project only; the game folder and ppuc know nothing of them.

- **Bus master:** on this page, `RS485 bus master`. The **PPUC/CPU** always starts the bus and
  has all three resistors on board: the 120 Ohm termination and the two bias resistors. A
  **USB-RS485 adapter** has at most one of them; say which in `Resistors on the USB adapter`.
- **Bus master built in:** where the master is: under the playfield, in the cabinet bottom, in
  the backbox, or outside the machine (an adapter at a PC). Placing it on the playfield page
  sets it too.
- **Place on the RS485 bus:** on each board's form, 1 for the first board after the master, in
  the order the cable runs. It is not the board's number: the number is its address, the place
  is where the cable goes.
- **Built in:** on each board's form, under the playfield, in the cabinet bottom, or in the
  backbox. Every board, and the bus master, can be placed where it is on the playfield page,
  under `Boards, from below` ([Playfield](06-playfield.md)).

The board's form shows its hardware, linked to its repository, with the size of the PCB. Below
it, and for all boards together above the wiring here, the tool says what to set:

- **The last board** terminates the bus: close its termination jumper. The others leave theirs
  open.
- **A USB adapter without termination:** the first board terminates the start too; keep the
  cable from the adapter to it short.
- **A USB adapter without bias:** one IO_16_8_1 biases the bus, the first one on it; every other
  board leaves its bias jumpers open. With no IO_16_8_1 on the bus, the adapter must bias it.

| Board | Termination (120 Ohm) | Bias | PCB |
|---|---|---|---|
| IO_16_8_1 | JP2 | JP1 and JP3 | 100 × 100 mm |
| IO_16x8_matrix | JP1 | none | 97.6 × 67.3 mm |
| Out_8x10 | JP1 | none | 97.6 × 67.3 mm |
| Opto_16 | JP1 | none | 99.7 × 67.3 mm |

The jumpers and sizes are from the boards' KiCad files at github.com/PPUC (the outline on
Edge.Cuts; the terminal blocks stand a little over it).

## The wiring diagram

`File -> Wiring Diagram...`, or `Wiring Diagram...` on this page, draws the wiring as an
exploded drawing: every board taken apart, with everything wired to it. It is drawn from the
same `io-boards.yaml` as `wiring.md`.

- **First sheet, the overview:** the bus master, the boards in the cable's order on the RS485 bus
  (A, B and GND), and the 5 V logic supply with each board's 5 V and ground. Each board says where
  it is built in, how its ADDRESS switch is set and which jumpers to close.
- **Then a sheet per board:** every connector, from the top, with what is on it. A free one says
  `free`. Virtual boards have no sheet; there is nothing to wire.
- **Switches** go from their connector to the switch, and from the switch to one **common
  ground**: a single rail that starts at the board's GND. No switch has a return wire of its own.
- **Coils, flashers, motors and lamps on the high power outputs** have **two wires of their own**,
  both back to the board: one from the output's own **+48V** terminal, one from the output (the
  driver). On an IO_16_8_1 each output has its +48V terminal right beside it (J11.3 and J11.4 for
  connector 17, J9.5 and J9.6 for connector 24); the sheet names them. The coil power comes into
  the board at J11.1 (48 V in) and J11.2 (GND power), never to the coils.
- **Never bridge** the coils' supply or return wires, not to each other and not to a common
  rail: each coil's pair keeps its current loop small, which keeps the interference (EMI) down.
  The drawing has no supply rail for that reason. A device on an input used as an output has
  no +48V terminal on the board; its supply wire is drawn to its own feed.
- **Matrices** show their column and row lines on the connectors, and a grid with each switch or
  lamp in its cell.
- **LED strings** show every position in the order the data runs, from the first LED on.
- **The PPUC/CPU** has a sheet of its own when LED strings hang on it: its four LED ports and the
  strings ([Effects](09-effects.md)). `wiring.md` has a section for them at its end.

**Wire colors** are drawn in their colors, base color with the tracer as a stripe, and named
above the wire: the colors entered on the devices (see Cable colors above). A wire without a color
is a grey dashed line with a blank, `________`, to write on.

- **Click a wire** to enter its color. It goes onto the device as its cable color, and can be
  undone like any other edit.
- **Click a device or a board** to open it in the editor.
- The top line counts the wires still without a color.

The names are as the manuals write them, abbreviated or in full: Blk, Brn, Red, Org, Yel, Grn,
Blu, Vio, Gry, Wht, Pnk, Tan.

**Variants:** with more than one, choose the variant at the top. The drawing is the machine with
that variant laid over it, as its `io-boards.yaml` is generated.

**To take it to the machine:**

- `Export PDF...` writes a PDF with one page per sheet, each page as large as its sheet (A3 wide).
- `Export SVG...` writes all sheets into one SVG.
- The command line writes the SVG too:
  `ppuc-config wiring-diagram <project> wiring.svg [--variant TITLE|ID]`.
