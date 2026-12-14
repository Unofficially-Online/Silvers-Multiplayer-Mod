# Macro arena: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/macro_arena.h` (before the move `lockstep_macro_arena.h`).

## 2026-10-30: macros in id hash order

A macro's address is per process, and any map keyed by macro pointer walks in that order: in a long two-client run,
6-7% of all macro pairs were inverted between the clients at tick 150, with the same 5157 macros on both. The loadout
order and order canon fixes repair two such walks; this fixes the order itself, also for the walks the scan missed
(`0x4fae20`, `0x4fc610`).

Macros are made after the gate arms: LoadLibraries (`0x9f3610`) runs for the saved game, and `0xa2d3d0` deletes every
macro (`0xa2d950`) before loading them again (every macro compared across the arm had moved). Arming before the load
is therefore enough.

Every U::Macro of the database comes from one allocation at `0xa2e7e0` (in `0xa2e7a0`): 0x200 bytes, alignment 0x10,
through SMem::Allocate (`0x14b7140`). That call is sent to a region of 2 TiB reserved at arm, one 0x200 slot per value
of the low 32 bits of the id hash, so address order is hash order whatever the base and whatever the order of
creation. The region is asked for at one fixed address, so the addresses themselves agree too, and with them anything
derived from a macro pointer; if that address is taken the region goes elsewhere (the status's base= says so) and the
order still agrees.

The hash is the database's own: FNV-1 over the id with a 64-bit state (`0xa2fe21`), each byte sign-extended, its key at
node `+0x20`. The constructor has not run yet at that call, so the id is worked out the way it will be: attribute
0x1ac of the node (`0xccff0`) if the node's `+0xc` is set, else the template's id, lower-cased (`0xa25904`,
`0xa266cc`..`0xa2673b`). The allocation site's registers carry the node (r13) and the template (r14); the stub moves
them into the second and third arguments. A slot is committed when first used and kept for its id: a macro made again
gets the same address, zeroed each time, so what an uninitialised read sees agrees as well.

Two different ids on one slot, or a second live macro with one id (a template instance without a name of its own),
take the next free slot. Those are the only two whose relative order can follow creation; they are counted and logged
(collisions, duplicates; the 5157 hashes of that run had none of the first).

The other U::Macro constructor (`0xa27180` from `0x8d21a0`) serves only the Lua export SetClusterBackground: a
temporary with an empty id, never in the database. It stays on the heap and is counted (ui=; its call `0x8d21d2` goes
through a counting stub).

Macros die in the deleting destructor (`0xa27100`, vtable slot 0). Its free at `0xa27148` goes to a route that takes
arena pointers and hands everything else to the native free `0x14dbee0`. This is the one exception to "restored at
stop": the route stays until the process exits, because arena pointers still exist then and the native allocator
cannot free them. Not routed: the unwinding of a constructor that throws (`0xb3590` from `0xa2e7a0`'s exception table),
which would hand an arena pointer to the native free; the constructor throws only when an allocation fails.

Fail closed: from the row drain, on the thread that makes macros, the database is audited at the first admitted tick
and every 600 ticks. A macro outside the arena, or at a slot its id does not lead to, stops the gate (stop reason 175)
with a row naming it; so does a failed commit, after which the macro is on the heap. An audit walk that ended early
proves only what it saw: it is reported (partial=), not a stop. Pins: the 32 bytes around each of the three calls.
Written by compare-and-swap at arm (the free route first: no arena pointer exists before it does), re-checked every
gate tick, the two allocation sites restored at stop. If a site's swap fails at arm, nothing lives in the arena yet, so
every site goes back, the free route too.

## 2026-12-02: one gate for both X4 builds

The sites, the attribute getter and the allocator calls go through the build table (`X4P`).
