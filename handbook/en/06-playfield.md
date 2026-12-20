# Playfield

`Machine -> Playfield` shows where the devices are on the playfield: a picture of it, with a
dot for each switch, lamp or coil that has a position. Positions are what a switch test, a slide
or someone looking for a part can point at later. They are playfield positions, as config-tool
kept them: from 0 to 1 across the playfield, and from the flipper end (0) to the top arch (1).

## Pictures

The location pages of the manual (switches, lamps, solenoids) or a photograph of the playfield.
`Add Picture...` adds one to the project. They are kept in the project file
(`project/media/locations/`), not in the game folder ppuc runs. A game imported from config-tool
brings its switch, lamp and solenoid location pictures along.

`Show` chooses what is placed: switches (with matrix switches), lamps and flashers (LEDs, matrix
lamps, lamp outputs), coils and motors, or everything. The picture follows: the switch location
page for switches, the lamp page for lamps, the solenoid page for coils, when the project has
them.

## Corners

A location page of a manual is more than the playfield: margins, a title, a legend, sometimes a
sideways scan. `Set Corners...` asks for four clicks on the picture: the playfield's corner
beside the left flipper, beside the right flipper, at the far right and at the far left of the
top arch. Positions are then drawn where they are on the page, and a click places a device at
the playfield position under it. A picture without corners is taken for the playfield itself,
flippers at the bottom. The wizard and config-tool's import bring the corners along with the
pictures.

## From a VPX table

`From VPX Table...` takes the playfield picture and the devices' positions from a finished Visual
Pinball X table. Visual Pinball X unpacks the table for it (the one under `Settings -> Run`).

- **The picture** covers exactly the table's playfield, flippers at the bottom, so it needs no
  corners. It is at most 2048 pixels high, a PNG.
- **Whose picture:** the machine's goes into every variant's game folder
  (`playfield/playfield.png`). A variant with art of its own, a custom game on the same
  playfield, gets its own instead, kept with the variant's files. `Nothing: positions only` takes
  the positions alone.
- **A variant's page:** under each variant, `Playfield` is the same page with the variant's own
  picture shown first; `From VPX Table...` there takes the picture for that variant. The
  positions stay the machine's, whichever page places them.
- **The positions** are the machine's: one playfield, the same for every variant. They come from
  the table's script first (`Set Lights(62) = l62`, a part's `_Hit` that sets
  `Controller.Switch(15)` or pulses switch 15, the lights a `SolCallback(17)` turns on), then
  from the parts' names (`l62`, `sw15`, `f17`, `sol3`). A device of several parts is at their
  middle.
- **The list** shows every device of the game the table has: where it is now, where the table
  has it, and how far that is. One far from where it is now is not ticked: more often a
  different lamp of the same number (the jets' LEDs of one lamp) or a wrong match than a moved
  device. `Tick All` and `Tick None` help with a game placed by hand before.
- Under the list: how many devices the dialog places and creates, and the lights without a lamp
  number (GI, decoration).
- **The Create page** lists the table's devices the game has nothing of that kind and number
  for. Each one ticked is created when you take over:
  - **What it becomes:** a switch (in the switch matrix when the game has one); a coil, a motor
    or a shaker as an output, by its name; a flasher as an output of the type flasher; a lamp in
    the lamp matrix, or else as an output of the type lamp.
  - **Its name:** from the table, changeable in the list. A solenoid's callback (`SolTrough`
    becomes `Trough`), else the part's name without its prefix and number, its words split
    (`LeftSlingshot` becomes `Left Slingshot`); a coil without one by its part (`Jet Bumper`);
    else `Switch 15`.
  - **Its number and position:** the table's.
  - **What stays for you:** the board and the port, and a coil's pulse times. No maximum pulse
    time is guessed. The issues list says what each still needs (`is on no board`,
    `nothing bounds this coil`).
  - **Ticks:** each row on its own; `Switches`, `Coils`, `Flashers` and `Lamps` above the list
    tick or untick a kind at once.
- **The GI page** of the dialog takes the table's general illumination for the game's GI LEDs
  (LEDs in the role `GI`, their number the GI string).
  - **The table's strings:** the collections its script switches with the WPC GI number
    (`GiCallback2 = GetRef("UpdateGI")`, `Case 4: For Each xx In GIString1`). Collections with GI
    in their name, and `gi12` lights in none, come without a number: a proposal.
  - **The game's string** for each: WPC GI 4 is GI string 5, as ppuc counts. `Not taken`
    leaves a string out.
  - **The bulbs:** a bulb and its glow at one place are one bulb. A light of a wide reach is
    likely an effect and not ticked; tick it, or untick a bulb, as the table needs.
  - **Which LED gets which bulb:** an LED placed already the bulb nearest to it, the others the
    bulbs left, in the table's order. The order is a proposal: drag the bulbs where they are
    under `Show -> GI`.
  - The table's GI lights only place the game's GI LEDs: an LED string's LEDs are never added
    or removed here. A string the game has no GI LEDs for says so; `Add GI Run...` on an LED
    string adds them ([Editing](03-editing.md)).

`Take Over` is one step for `Edit -> Undo`. The picture shows first on the page from then on.

## In ppuc's tests

When a game folder has a playfield picture, the generator writes `playfield/playfield.yaml`
beside it: every active switch, lamp, flasher and coil with a position. ppuc's switch, coil,
lamp and flasher tests then show the playfield beside their list, with a dot on each device:
the switch closed, the lamp chosen or the one the walk is at.

## Placing

The list has one entry per number of the original game: `Lamp 84 Left Jet 1`, `Flasher 21`,
`Switch 15`. A number lit by several LEDs (for a brighter insert, or one lamp in five jets) shows
them below it; placing the entry places all of them, and each can still be placed on its own.
Behind an entry is its cell of the grid.

`Grid` lays a grid over the playfield: columns A to J from the left, rows 1 to 22 from the top
arch. A position can be named by its cell ("lamp 11 is in C3") and checked against the picture.

A device's marker, on the picture and beside it in the list, says what it is:

- **Lamp:** an orange dot.
- **Flasher:** a pale dot in a ring (an output of type `flasher`, or an LED with the role
  `flasher`).
- **Switch:** a blue square.
- **Opto:** a blue diamond with a line through it: a switch on an `Opto_16` board, or a matrix
  switch with `Opto` ticked in its form. The switch matrix itself does not say which of its
  switches are optos, so tick it there by the manual's switch matrix; it stays in the project and
  is not written to the game folder. A project from before the field shows them as switches.
- **Coil:** a green hexagon.

- Choose a device in the list on the left (grey: not placed yet) and click the picture where it
  is. The next device not placed is chosen, so a row of them is placed click by click.
- Drag a dot to move it.
- Click a dot to choose its device in the list; double-click it to open the device's form.
- Right-click a dot to take the device off the playfield.
- Zoom in to read a scanned page: Cmd/Ctrl with the mouse wheel, or a pinch on the trackpad,
  zooms where the pointer is, from 25 % to 800 %; `+` and `−` above the picture zoom around its
  centre, `Fit` fits the whole picture again, larger or smaller. Below 100 % the picture sits at
  the top left. While zoomed, the wheel or a drag with the middle mouse button moves
  the picture. The dots grow with the picture, as an insert does, so a device is placed as precisely as
  the scan allows.

Each placing is one step for `Edit -> Undo`. In `Summaries`, the `Playfield` column shows a
device's position.

## GI

`Show -> GI` shows the GI LEDs, the general illumination's bulbs:

- **The list:** one entry per GI string (`GI string 5 (WPC GI 4)`), its LEDs below it.
- **The markers:** a small sun for each bulb, in its string's colour, with its place on the LED
  string.
- **Placing:** choose a string and click: its next bulb not placed yet goes there, and the
  string stays chosen for the next. A bulb chosen goes there itself. Drag a bulb to move it.

## Boards, from below

`Show -> Boards, from below` turns the playfield over: the picture is mirrored, as someone sees
it lying under the playfield, and the boards built in under it are drawn in their size.

Each board shows only numbers, so that boards side by side stay readable:

- **In the middle:** the board's number (the bus master: `CPU` or `USB`).
- **In the blue circle:** its place on the RS485 bus.
- **Everything else** (name, type, where it is, its jumpers) is in the list and in the tooltip
  when the pointer rests on it.

On its right, a simple sketch of the cabinet, at the same scale:

- **Cabinet bottom:** the cabinet's floor seen from above, inside its walls, the back at the top
  and the coin door at the bottom.
- **Backbox:** its back wall seen from the front.
- **The side view** below the backbox shows where the two are in the machine.

- **No art from below:** the plywood with its holes and its inserts, as it looks under the
  playfield. `From VPX Table` takes it with the picture. `Draw Underside` takes it from the
  project's table ([Machine](04-machine.md), Assets) without asking; its menu, or
  `Underside from VPX Table...` when the project has none, from another table. Neither takes anything else of the
  table, the positions least of all. Without a table, plain plywood.
- **What the table says:** the inserts are its insert lights (their image is the playfield's,
  or they are on a layer called Inserts), the holes where its picture is transparent and its
  kickers (saucers, scoops, poppers behind walls, the outhole and the trough; not an
  autoplunger). What a table has only as a 3D model, a hole cut into a primitive, a ramp's
  opening, is not drawn.
- **Which boards:** all real boards, each in the area its form names (`Built in`). One not
  placed yet is grey in the list. A board built in nowhere yet shows where its name suggests it
  is (`Playfield 2`: likely under the playfield); `Take Likely Mounts` sets that for all of them
  in one step.
- **Placing:** choose a board in the list and click where it is: under the playfield, in the
  cabinet bottom or in the backbox. Drag it to move it.
- **Where it is built in follows:** a board put into another area is built in there now; its
  `Built in` changes with it. Beside the areas nothing is placed.
- **The bus master** is at the top of the list: the PPUC/CPU or the USB-RS485 adapter, as the
  machine's `RS485 bus master` says. It is placed and turned like a board, a blue box; where it
  is put is its `Bus master built in` ([Wiring](05-wiring.md)). An adapter at a PC beside the
  machine is `Outside the machine`: the bus then starts below the cabinet's front.
- **Turning:** grab a corner of the chosen board (the white dots; the pointer becomes a turning
  arrow) and drag it around: whole degrees, with Shift steps of 15°, the angle shown while
  turning. Or right-click it, `Turn Left (90°)`, `Turn Right (90°)`, or `Turn to an Angle...`.
  The yellow edge is the board's top as its KiCad file draws it.
- **The sizes:** on this page.
  - `Playfield width (mm)` and `Playfield length (mm)`; not set, a WPC playfield's, 514 × 1067
    mm (20.25 × 42 inches).
  - `Cabinet bottom width (mm)` and `Cabinet bottom length (mm)`; not set, some 560 × 1310 mm.
  - `Backbox width (mm)` and `Backbox height (mm)`; not set, some 710 × 710 mm.
- **The devices** placed on the playfield are shown pale, to see what a board is near.
- **The RS485 bus** is drawn from the bus master through the boards in the order of their `Place
  on the RS485 bus`, each at its place in its area.
  - A board or master not placed yet is a tag in its area.
  - **Laying the cable:** drag the line to make a corner there, drag a corner to move it.
    Double-click a corner, or right-click it, `Remove Corner`, to take it away;
    `Straight Line Here` takes all of a connection's corners away. Without corners the cable
    runs straight from stop to stop.
  - The corners belong to the connection between two stops; when the order on the bus changes,
    a new connection starts straight.
  - The last board marks the jumper that terminates the bus (`JP1`, `JP2`) below it.
  - Below the list the tool says what to set on each board ([Wiring](05-wiring.md)).

Where a board and the bus master are, the board's place on the bus and the sizes are the project's only: not in
the game folder.

## Documents

`Machine -> Manual and Sources` keeps the original manual, the rule sheets and tips, and the
project's other documents in the project (`project/media/manuals/`) ([Machine](04-machine.md),
Manual and sources). Like the pictures, they never go into the game folder or an export. A game
imported from config-tool brings its manuals along.
