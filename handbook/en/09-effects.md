# Effects

An effect is something a board plays by itself: a coil or lamp of an output pulsing in a
pattern (an output's effect), or a pattern running along an LED string (an LED effect). Add one
by right-clicking an output or an LED string in the tree; `Summaries -> Output Effects` and
`Summaries -> LED Effects` list them all.

## What starts an effect

- **Rules:** every effect has a machine name; a rule starts it with
  `ppuc.effectTrigger("name", value)`.
- **The board itself**, without waiting for the host: `Triggered by` a switch or a lamp,
  `Trigger number` (the switch's or lamp's number), and `Trigger when it goes to` (1 when it
  closes or lights, 0 when it opens or goes out). All three or none: an effect with only some of
  them is an error, as libppuc refuses it.

## LED effects

- **Effect:** the pattern, by name (`comet`, `breath`, `fire_flicker`, ...), as libppuc knows
  them; the number behind it is what is written. An output's effect offers `sine`,
  `ramp_down_stop` and `impulse`.
- **Colors:** one to three, each with a color picker; leave the others empty. An LED effect
  without a color is an error.
- **Segment:** the number of the string's segment it runs on (below); 0 on a string without
  segments.
- **Gamma correction**, **Fade rate** (0-7) and **Size** (0-3) refine some patterns; not set,
  the pattern's own.

## The preview

An LED effect's page plays it above its fields, and `Summaries -> LED Effects` plays the
current row's below the table: a line of LEDs across the window, as many as the effect's segment
has, or the whole string's number of LEDs without a segment. It runs WS2812FX, the library
io-boards runs, at the version io-boards is built with, with the effect's pattern, colors, speed,
reverse, gamma, fade rate and size as libppuc sends them, so what you see is what the string
will do. It follows every change at once. An effect with a duration plays that long, stays dark
a moment and starts again. The brightness of the string is left out: the preview is at full
brightness.

## Segments of an LED string

On an LED string, `Segments` divides it into parts an effect runs on alone, each with a number
and its first and last LED position, counted from 1: `1: 1-10, 2: 11-20`. A segment beyond the string's LEDs,
or a number used twice, is an error; an effect naming a segment the string does not have is a
warning.

Every position a segment covers gets a **segment LED** under the string, as config-tool made
them, so that nothing on the string is a gap and each can be given a kind: "Playfield segment 1
LED 20". They come and go with the segments; an LED of its own at a position (a lamp, a GI LED)
takes the place of the segment LED there. Segment LEDs are never written to the game folder:
the segments describe them to the board.
