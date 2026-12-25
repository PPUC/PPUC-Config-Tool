# New Game From the Manual

`File -> New Game From the Manual...` builds a whole game from the operator manual's tables, as
config-tool's wizard did: boards, switches, coils with their power and pulse times, flippers with
their buttons and end-of-stroke switches, lamps, flashers and GI as LEDs, and where they are on
the playfield.

1. Choose the platform and `Copy Prompt`.
2. Open an AI chat, attach the manual's Switch Matrix, Lamp Matrix and Solenoid/Flashlamp Table
   pages (and the location pages, if the manual has them), and paste the prompt.
3. Paste the JSON the chat answers with, or `Load File...` a JSON file. Anything that produces
   this JSON will do: the format is the contract.
4. Add the location pages, if there are any: they become the playfield page's pictures, with the
   playfield's corners the chat read.
5. `Check` reads the JSON. What cannot be used is listed, each with where it is
   (`coils[3] ("Knocker") has solenoid type ...`); correct the JSON and check again.
6. The preview shows what will be created: the boards with what is on each, the flippers (each
   on one board), and what is worth knowing: guesses the tool had to make, devices left out,
   motors without a maximum pulse time.
7. `Create Game` opens it, not yet saved. Check the numbers against the manual: they decide what
   is wired where. Then save it.

How the devices are spread over the boards follows config-tool: by their position on the
playfield where there is one, jets and slingshots on boards of their own, each flipper's button,
end-of-stroke switch and windings on one board. The JSON is kept in the project, so the game can
be built again from a corrected version.

What the tool sets by itself:

- **A flipper's channel** follows from its coil numbers, not from where it sits: its button and
  end-of-stroke switch are the ones the ROM reads for that channel. Road Show's upper left
  flipper is on WPC's upper right channel (33/34, button 116); it keeps the name the JSON gives
  it.
- **What WPC fixes for every machine**: the game-on solenoid (31), the coin door switch (22,
  when the switch list has it) and that the boards drive the flippers.
- **Coils that work without a game**: every coil and motor the ROM drives itself, so that it can
  empty its locks after the game. Not the flippers, slings and jets.
- **PinMAME's numbers**: a machine converted to PPUC has no auxiliary driver board, everything
  is on the io-boards, but the ROM and the VPX tables still drive its outputs. So they keep
  PinMAME's numbers: WPC's 8-driver board, 37-44 in the manual, becomes 51-58. The JSON carries
  the manual's numbers.
- **Flashers as LEDs**: each flasher gets 3 LEDs next to each other in its string, all switched
  by its number; a flasher's `leds` gives another count (a dome often takes 5). A real flasher
  bulb on a PWM output is possible, but the wizard does not plan one; add it by hand.
- **Coils on flasher drivers**: some games drive a gate or an eject from a flasher driver
  (Congo's map eject and gates). The table says Flasher, the part number names a coil: the
  prompt makes it a coil. A pair of the flipper block that drives a post or an eject is a pair
  of coils, no flipper; every flipper winding is in `coils` as well.
- **Cautious drive values**, to be tuned on the machine: a coil marked `held` (a diverter, a
  gate, a lock-up pin) kicks at full power for 50 ms, then holds at 64 of 255 for at most two
  seconds; a motor runs at 64 of 255, or at the power for its `voltage` on the 48 V coil rail
  when the manual gives one; a sling or a jet gets a 30 ms kick and a 100 ms cool-down. The
  preview lists each of them.

On the command line, `ppuc-config wizard <devices.json> <new.ppuc | project folder>
[--title TITLE]` builds the game from the JSON and saves it, with the original ROM as its
variant.
