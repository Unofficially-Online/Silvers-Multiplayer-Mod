# Nav octree sites: history

The module: `determinism/navigation/nav_octree_sites.h` (before the move `lockstep_nav_octree_sites.h`). Newest last.

## 2026-10-29: an invalidation count one apart
The nav octree status's `invalidations=` count (every call of the invalidation `0x75b130` with an object ID) differed
by one between clients from the first admitted tick on (for example 269,897 / 269,897 / 269,898 at tick 1), while the
about 374 invalidations of the run itself agreed. The extra call was made while the snapshot loaded (with the same
number of ID assignments on every client, so no extra object), and it dropped no record (nothing requested at tick 1;
76 records assigned, agreed and shown alike).

The five sites, each calling `0x75b130`, which drops the object's octrees and pending requests and, outside app state
4, adds it to the invalidated set:
- `0x7450d3`, Positional slot 586 (also reached from Destructible, UIElement and two UI functions), when slots 874
  and 894 allow it;
- `0x745255`, Positional slot 587 (from Galaxy, Highway, Zone, Object, Player, Entity, Bullet, Region, Sector,
  HoloMap and others), the same test;
- `0x753510`, Positional slot 701, the attention change: `Component::SetAttention` writes the level (`+0x1ec`) and
  calls slot 701 with (old level, was active, new level, is active); leaving the active range invalidates here,
  entering it asks for the octrees through the request `0x75b280`. Attention follows the local player and camera in
  X4 (PeriodicAttentionRefresh, Ship slots 366/367, Zone slot 674, ConnectTo), so this is a per-client input until the
  gate's attention modules align it;
- the tail jump `0x75b2f2` of the creation request (called from `0x75356e`, `0x51c25a`, `0x51c8a6`), for an object
  that slots 688/894/895 say gets no octree;
- `0x784691`, Sector's destructor (secondary vtable slot 2).

Each call is counted by phase, site, return address (for the tail jump: the request's caller), object class (its
vtable RVA) and thread class, with calls without an object ID, the last object and the first and last tick. Phases:
menu until the load is observed (boot phases 0 and 1: the main menu's own universe still runs, on wall-clock time),
load until the first admitted tick, run after it. The probe logs the table at the first admitted tick and at the stop
(NAV_OCTREE_SITE rows) and per-site totals per tick (NAV_OCTREE_SITES).

## 2026-10-29: the answer, the main menu's universe
In the first run with it the only difference was the tail jump reached from `Destructible` slot 148 through
`0x51c790` (which re-asks a ship's octrees when a nav-relevant component is connected under it), on one large ship
(22 or 23 calls) and once on a medium ship. Their runtime IDs were far below the save's: they belonged to the main
menu's background universe, which runs on wall-clock time between the arming and the load and is destroyed by the
load (its sectors' destructors invalidate then). No record existed then, and the IDs are not handed out again, so
nothing after the load can see them. Menu rows are expected to differ; load and run rows must not.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
