# Add a trap

Start with a comparable [trap definition](../../data/json/traps.json) and trace its action in
[trap functions](../../src/trapfunc.cpp) or the registered Lua action. Placing the trap on a
tile is separate from defining it. Do not choose an action from its name alone: confirm which
creatures trigger it and what remains after activation.

Verify placement, activation, and the resulting tile or trap. Check failure or immunity if the
action has either, and check disarming or removal separately when those are supported.
