# determinism: the same simulation on every client

The fixes that make X4's simulation run the same on every client, by what they make deterministic:

- `attention/` what is simulated at which detail near each player (view points, scenes, cameras, regions)
- `creation/` identities of created objects; `random/` X4's random draws, keyed; `float/` floating point
- `physics/` bodies, contacts, bullets, damage; `flight/` and `navigation/` movement, pathing and travel
- `scripts/` AI scripts, events and orders (`md/`, `npc/`, `radar/`); `threads/` the worker layout and
  background jobs

Each fix is off by default in the bare gate; a session's defaults turn the proven ones on
(tools/dev/native_gate_defaults.lua). Tests of each folder are in its `tests/`, the script-facing functions
(`gate.*`) of its modules in its `lua/` (a module split into parts, like the view points, keeps them in its
parts folder).
