# ppuc's offline rules simulator

`sim.lua` is ppuc's `lua/sim.lua`, unchanged: the sandbox its kit and the games test their rules in,
with a mock `ppuc` and virtual time. ppuc's packages carry the kit (`lua/kit`), not the simulator,
so the tool has its own copy for *Rules on the Playfield* (`core/sim/RulesPreview`), built into the
core together with `core/sim/rules_preview.lua`.

To update: copy the file again. The tests compare it with the ppuc checked out beside this
repository, where there is one.
