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

## Placing

- Choose a device in the list on the left (grey: not placed yet) and click the picture where it
  is. The next device not placed is chosen, so a row of them is placed click by click.
- Drag a dot to move it.
- Click a dot to choose its device in the list; double-click it to open the device's form.
- Right-click a dot to take the device off the playfield.
- Zoom in to read a scanned page: Cmd/Ctrl with the mouse wheel, or a pinch on the trackpad,
  zooms where the pointer is, up to 800 %; `+` and `−` beside the picture zoom around its centre,
  `Fit` shows all of it again. While zoomed, the wheel or a drag with the middle mouse button moves
  the picture. The dots keep their size, so a device is placed as precisely as the scan allows.

Each placing is one step for `Edit -> Undo`. In `Summaries`, the `Playfield` column shows a
device's position.

## Documents

`Machine -> Manual and Sources` keeps the original manual, the rule sheets and tips, and the
project's other documents in the project (`project/media/manuals/`) ([Machine](04-machine.md),
Manual and sources). Like the pictures, they never go into the game folder or an export. A game
imported from config-tool brings its manuals along.
