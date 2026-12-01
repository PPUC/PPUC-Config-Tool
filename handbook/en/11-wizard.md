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
