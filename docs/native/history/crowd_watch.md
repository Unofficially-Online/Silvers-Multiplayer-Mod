# Crowd watch: history

Why the crowd watch was made, what X4's crowd simulation does with a walk, and what it found. The module:
`src/native/engine/diagnostics/watches/crowd_watch.h` and its parts in `diagnostics/watches/crowd_watch/`.
Newest last.

## Why (5 Dec 2026)

In the rooms action test with the players apart, player 2's guide figure was given X4's NPC walk (start_actor_walk)
and stood still when player 1 was not at that station. With both players there it walked from the same bay.
Attention, the interior's nav mesh and X4's walk check were the same in both cases.

## What X4 does with a walk (9.00 image)

- The walker is an agent of a Detour crowd. Its NPC's movement controller (Component `+0x200`) is a
  `U::CrowdAgentController` (vtable `0x2ad0e30`) for the walk's length: `+0x70` the NPC, `+0x80` the object whose
  interior nav helper holds the crowd. The NPC's agent index is NPC `+0x420` (-1: none).
- The helper: `AI::NavMeshCache` (`*0x6cf21f8`), its tree of helpers by object ID at `+0xd0` (`0x75b300` looks it up:
  root at head `+8`; a node's children `+8` and `+0x10`, its key `+0x20`, the helper `+0x28`). Helper `+0x10` is the
  crowd (`{int agents; agent *}`), `+0x18` the game time of the crowd's last update.
- An agent is `0x270` bytes, Detour's dtCrowdAgent with 32-bit polygon references: byte 0 active, byte 1 its state (0
  invalid, 1 walking, 2 on an off-mesh link), byte 2 partial, `+0x8` the path corridor (its place first; `+0x28` the
  number of polygons on its path), `+0x30` the local boundary (to `+0x164`), `+0x1a0` its place as integrated, `+0x1d0`
  its velocity, `+0x250` the target's state (0 none, 1 failed, 2 valid, 3 requesting, 4 and 5 waiting for the path),
  `+0x254` the target's polygon, `+0x258` its place. The offsets from `+0x250` on were read off the bytes that change
  in a live walk: `+0x164` is where the per-step timers begin, and `0x571450` clears `+0x1b8`, `+0x250`, `+0x254`,
  `+0x264` and `+0x268`.
- The crowd is stepped by Component::Move `0x748120` of the object that has the helper (dt = now minus helper
  `+0x18`, the library's update `0x151a710`). The agent's step is taken over by the controller's own move (vtable slot
  33, `0x5732d0`, called from the NPC's Component::Move at attention 5 and up). That needs the NPC's attention at 9 or
  more, the helper, an active agent with a target, and two rays cast down through the zone's physics scene (slot 943)
  before it moves the NPC.

## Reading the row (5 Dec 2026)

A walk can stop in three places, and the row tells them apart for one NPC, sampled once a step where the step's
display sample is taken (slot 10 of a step frame, on the MoveWorker, the simulation at rest):
- the crowd is not stepped: `time=` stays (the helper's time does not change from sample to sample);
- the agent has no target or died: `target=` and `active=` stay behind `walking=`;
- the crowd moves the agent and the controller does not take the step (its ray casts): `agent=` counts on (the
  agent's bytes change) while the figure stands.
The helper tree is read without X4's lock. A read that does not hold together (a node off its bounds, an agent index
off the crowd) counts `torn=`, and that sample is left out.

## The step's detail (5 Dec 2026, second pass)

What Detour's update had to work with: the crowd's dt read off the agent's own timers, which the update advances by its
dt (`+0x164` the topology timer, `+0x26c` the replan timer: dtCrowd::checkPathValidity `0x151a100` adds dt to `+0x26c`
for every walking agent), and off the helper's clock (helper `+0x18` is the TLS game time of the thread that stepped it,
set right after the update). The corridor's first polygons and the query filter tell a wall from a filtered neighbour:
the nav query is crowd `+0x13c8` (its `+0` the dtNavMesh: `+0x30` max tiles, `+0x50` tiles of `0x68` bytes, `+0x58`,
`+0x5c`, `+0x60` salt, tile and poly bits; a tile: `+0` salt, `+8` header with `+0x18` polygons, `+0x10` polys of
`0x20` bytes, `+0x18` verts, `+0x20` links of `0xc`). The filter is crowd `+0x380` + type times `0x104` (`+0x100`
include, `+0x102` exclude flags).

## Asking X4 again (5 Dec 2026, third and fourth pass)

The library's moveAlongSurface (`0x15138a0`) was asked again with the update's inputs, as dtPathCorridor::movePosition
(`0x151c320`) calls it, under the helper's lock (`+0x20`, try only). Its only side effect is the query's own scratch
node pool, cleared at the start of every query. Then the update's own corridor move was watched: movePosition's entry
(`push rbx; push r15; sub rsp,0x118`, 11 bytes) moved to a trampoline on the watch's page and the entry jumps to a stub
(its only caller is the update, at `0x151bdbd`). For the watched agent the stub notes the npos the update hands over,
the corridor's place before and after, and the answer.

## Found and fixed (5 Dec 2026)

X4 tests nothing like "player 1 is here". The crowd was stepped with the step's dt and X4's own moveAlongSurface moved
the agent, but the update's corridor move was handed an npos at the corridor's own place with player 2's feet height.
Player 2's U::Player wrote it: Player::Move (`0x71325d`) writes the player's feet into the crowd agent at its index
(Entity `+0x420`) of the walkable it stands in, and a slot's player changes rooms by the gate's upward pointer, never
by X4's ConnectTo, so its index stayed the one from its ship's crowd. On the dock that index named another entity's
agent. The fix (players/on_foot/pilot_foot_agent.h): before each Move of a slot's player its index must name its own
agent where it stands.
