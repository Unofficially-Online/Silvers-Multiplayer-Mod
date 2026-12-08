# src/native: the native code

- `net.c`, `build.py`: the small Lua UDP module (x4lan_net), no game hooks.
- `portable_math/`: our own libm and decimal reader, the same bits on every machine and both gates.
- `engine/`: the lockstep gate (x4lan_gate_64.dll). One translation unit, `engine/core/gate.c`, includes every module
  header in a fixed order; the builds pass `-I src/native/engine`, so a module names another by its path from there
  (`#include "players/slots/pilot_slots.h"`). Build and test: `python tools/dev/build_native_gate.py --zig <zig 0.15.2>
  [--test --native-image <X4.exe>]`. Tools read the tree through `tools/dev/native_tree.py`.

## engine/, by purpose (each folder's tests in its `tests/` subfolder)

| Folder | What is in it |
|---|---|
| `x4/` | X4 builds and the 9.00 RVA map, code pages, thunks and unwind data for our hooks |
| `core/` | the gate itself (`gate.c`), the step, tick rate, seeds, CPU and timer setup, the Lua ABI |
| `core/net/` | peers, relay wire, crypto, NAT, lookahead and the adaptive step rate |
| `determinism/attention/` | view points (`view_points/`), view scenes and cameras, region camera, ship bodies, hybrid sectors |
| `determinism/creation/` | portable identities and the registry of created objects, runtime IDs, macro order |
| `determinism/flight/` | flight, solver start, own and near solvers, splines, docking |
| `determinism/float/` | floating point that X4 computes differently per machine: redirects, exact reciprocals, rotation |
| `determinism/navigation/` | nav mesh and octree, pathing passes, travel, temp zones, jump gate sweeps |
| `determinism/physics/` | bodies, shapes, contacts, islands, bullets, weapons, damage, physics calls |
| `determinism/random/` | X4's random draws keyed per actor, event, job, thread and creation |
| `determinism/scripts/` | AI scripts, events and orders; `md/` (MD script draws), `npc/` (NPC actions), `radar/` (Gravidar) |
| `determinism/threads/` | the worker layout, area jobs and reader-lock signals |
| `players/` | players 2..N as X4's player 1: `slots/`, `input/`, `camera/`, `on_foot/`, `missions/`, `factions/`, `inventory/` |
| `presentation/render/` | what each client draws between steps: frames, display, shots, smoothing, animation clocks |
| `presentation/ui/` | HUD, map, scan, speech and sound per client; `replay/` (UI events replayed), `menus/` |
| `session/` | saves, leave, SETA, world hash; `join/` (hot join) |
| `diagnostics/` | status rows, crash notes; `census/`, `watches/`, `traces/`, `transitions/`, `world_trace/` |
| `linux/` | the native Linux gate, frozen as it is (written off; kept buildable, not extended) |

`engine/build.py` and `engine/signatures.py` are the Zig pin and signature helper the build tools import.
