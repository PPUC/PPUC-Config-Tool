# Slides

When nobody has touched the machine in attract mode for a while (`[Attract] SlidesIdleMs`,
a minute by default), ppuc shows the game's slides on the backglass screen: a photograph of the
playfield with the targets marked and a line or two saying what they do. Any switch ends them.

The slides are under `Slides` in the tree, in their order. Right-click `Slides` (or the game) to
add one; `Machine -> Summaries -> Slides` lists all of them.

## A slide

- **Title**: the heading.
- **Order**: slides are shown from the lowest order up.
- **Text**: the words, over several lines if need be.
- **Shown for (ms)**: how long it stays; not set, ppuc's `[Attract] SlideDurationMs`.
- **Enabled**: off, the slide stays in the project but is not shown, as an unpublished slide in
  config-tool. A set for a show, switched off afterwards.
- **Variants**: the games whose attract mode shows it; none checked, all of them. A custom game
  explains its own rules on its own slides.
- **Picture**: one of the game's slide pictures, or none for a slide of words only. Several
  slides may share a picture, each with its own markers: one playfield photograph, marked
  differently on each slide. `Add Picture...` adds a file as a new picture and gives it to the
  slide.

A slide needs a picture or words; one with neither is a warning, and ppuc would leave it out.

## Markers

On the picture below the fields:

- **Click** the picture to mark a target: a numbered ring, the next number.
- **Drag** a marker to move it.
- **Drag the dot** at the start of an arrow to change its direction and length: draw the line
  a ball takes to the target. (Alt-dragging from the marker does the same.)
- **Right-click** a marker for its number (0 for none), the side its arrow comes from (left,
  right, above, below and the four diagonals) instead of a drawn start, or to delete it.

Positions run from 0 to 1 across the picture, so they stay on the targets on any screen.

## Music credits

The credits of the game's music (its variant's `Media`) are added as slides at the end, two
tracks to a slide, as config-tool did. They are not slides in the tree: edit the credits on the
music, and a track removed takes its credit with it.

## From config-tool

A game imported from config-tool keeps every slide, published or not (an unpublished one is a
disabled slide), with its markers; each photograph is written once into `slides/`, however
many slides use it. The game folder ppuc runs gets `slides/slides.yaml` and the pictures.
