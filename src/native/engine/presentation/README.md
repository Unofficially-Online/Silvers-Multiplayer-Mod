# presentation: what each client shows

What a client draws, plays and shows for its own player, apart from the shared simulation:

- `render/` frames, the display clock, shots, smoothing between steps, drawing ahead, animation clocks
- `ui/` the HUD, map, scan modes, speech and sound per client; `ui/replay/` the UI events replayed in the
  simulation (guards, holds, keys, exports); `ui/menus/` the build, trade, construction and settings menus

Nothing here may change the simulation: a client's own view only. Tests of each folder are in its `tests/`,
the script-facing functions (`gate.*`) of its modules in its `lua/` (a module split into parts keeps them
in its parts folder).
