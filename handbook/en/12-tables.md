# Summaries and Colors

## Summaries

`Summaries` in the tree lists every kind of part the game has, with how many: under `Machine`
`Switches (58)`, `Outputs (17)`, `LEDs (240)`, under `Variants` `Rules` and `DIP Switches`. Select one to see all parts of that kind in a table, a column per
field. Click a column's header to sort by it; drag a header to move the column.

- **One cell:** double-click it, or select it and type or press F2. A list (a board, a choice)
  is set as soon as something is chosen; a number or a text when you press Return or move to
  another cell.
- **Many rows at once:** select the rows (Shift-click, Cmd/Ctrl-click, or drag), then
  - right-click a cell and choose `Set <field> of N Selected...`. The dialog starts with the
    first selected row's value; OK sets what it shows in all selected rows;
  - or edit a cell of one of the selected rows: what you set there is set in all of them.
    A check box of a selected row works the same way.
- **Duplicate**, **Copy**, **Paste** (right-click): copies of the selected parts with what
  belongs to them (an output's effects, a board's devices), each with the next free number and,
  on a board, the next free connector; see [Editing](03-editing.md).
- **Renumber...** (right-click): numbers the selected rows from a first number, in steps you
  choose, in the order the table shows them. Sort the table first to choose the order.
- **Delete** (right-click, or the Delete key): the selected parts with what belongs to them.
- **Open in Form** (right-click, or double-click a cell that cannot be edited here): the part
  in its form. Lists of switches (an output's stop switches) are edited there.

- **Shift Positions...** (LEDs, right-click): moves the selected LEDs along their string, by as
  many positions as you say: when a string got a few LEDs more at its start.
- **Count LED Kinds...** (LEDs, right-click): how many LEDs of each kind the selected rows have,
  or all LEDs of the game when one row or none is selected: what to buy.

Each of these is one step for `Edit -> Undo`, however many parts it changed. Rows with an
error are red; their issue is the first cell's tooltip.

## Colors

An LED's color is shown as a swatch beside its text, in the form, in the LEDs' table and in
the tree. Type the color as `RRGGBB` (or `WWRRGGBB` on a string with a white channel), or
click the swatch (in a table: double-click the cell) for a color picker. The picker's custom
colors are the colors the game's LEDs already use, the most used first, so that the same red
stays the same red. Picking a color keeps an LED's white channel as it was.

To give many LEDs one color, select them in the LEDs' table, right-click the color cell and
choose `Set Color of N Selected...`.
