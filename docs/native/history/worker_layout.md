# Worker layout: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/threads/worker_layout.h`
(before the move `lockstep_worker_layout.h`). Newest last.

## 2026-11-21: X4 sizes two simulation structures from the PC's thread count

`JobThreadManager` (`0x14bcf80`) stores clamp(logical processors - 2, 4, 32) at `[*(0x6cf1540)+0x528]`, counting
every RelationProcessorCore mask of GetLogicalProcessorInformation: 30 on a 16-core/32-thread PC, 22 on 12/24, 14 on
8/16. Two structures follow it:
1. The PathingManager's constructor (`0xeabb9e`) makes k1 = max(1, min(W-1, floor(2W/3))) batches of kind 1 at
   `+0x198` and W-k1 of kind 0 at `+0x180` (30: 10 + 20; 22: 8 + 14). AssignAgentToBatch (`0xeaf2b0`) deals every
   new Agent round-robin (indices `+0x1b8` / `+0x1c0`, modulo the vector's size) into them. So two PCs put the same
   ships into other batches, and the pathing decisions of the session defaults follow the batches: the path budget's
   N full updates per batch and pass, the travel determinism's batch order. Read live on one PC: 30 workers, batches
   10 + 20, the 20 of kind 1 holding about 500 Agents each. Two PCs with other thread counts part within ticks; a
   test on one PC never sees it, since both clients have the same count. The hot join's PATH section refuses a
   joiner whose counts are not the session's (why=shape check=batches).
2. `XPhys::XJobSystem::GetMaxConcurrency` (vtable `0x2a2aba0` slot 1, `0xc5940`) returns the same count to Jolt,
   which sizes its jobs by it. Every Jolt job runs on the MoveWorker in insertion order, so the count most likely
   changes no result; it is fixed as well because it costs nothing.

The module lays out both as X4 does for W on every client. Before the world's first pass (the first pathing wake
after the arm, in `path_release`, while the pathing thread waits) the two batch vectors are resized with X4's own
code: reserve `0xf1fad0`, a batch's list `0xf16920` as the constructor makes it, destroy range `0xf28870` for the
surplus. Both round-robin indices are set to 0, and slot 1 of the XJobSystem vtable returns W. Every batch must
still be empty (count 0, cursor at its sentinel). Agents the load put on the new-agent list (`+0x170`) are dealt at
that pass, into the new layout from index 0. Otherwise nothing is written and the first admitted step stops
(reason 224, stage occupied). A batch is 0x20 bytes: kind byte `+0`, count `+8`, sentinel `+0x10`, cursor `+0x18`.

The test switch gives one client another PC's layout: {slot, W'} as without this module, {slot, P, W'} first as X4
lays out a PC with P workers, then as for W'.

## 2026-11-21: grow the vectors from empty

X4's reserve copies every batch with `0xf28d00`, cursor included, so a copied batch's cursor named the old batch's
sentinel, which the reserve then freed (stage layout in a test run). The batches are empty, so when the capacity is
too small they are destroyed and all made anew from an empty vector, as the constructor grows it.

## 2026-11-21: the Linux twin

X4's Linux build counts `sysconf(_SC_NPROCESSORS_ONLN) - 2`; `linux/gate_worker_layout.h` is the twin with the same
Lua calls, status text and stop reason.

## 2026-12-02: one gate for both X4 builds

Addresses go through the build table.
