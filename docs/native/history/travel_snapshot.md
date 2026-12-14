# Travel snapshot: history

Why the pathing pass once read formation leaders' travel flags from a copy, and why it is off now. The module:
`src/native/engine/determinism/navigation/travel_snapshot.h` (before the move `session/travel_snapshot.h`). Oldest first.

## A static audit of the leader reads (29 Oct 2026)

Every formation-leader dereference reached from the pathing pass (leader = `*(*(agent+0xf20)+0x48)`) was audited in
X4 9.00. Reads of the leader's bank go through the read selector (`0xe86469`, `0xe8acd4` via `0xeb2faf`). `+0xef8`
(`0xe93b39` via `0xe8cbdd` and `0xe90d57`, `0xe8d0f2`, `0xeb6359`) and `+0xef0` are written only by constructors,
loads and MoveWorker orders (`0xe856f8`, `0xe93605` via `0xe981ff` / `0xeac432`, `0xeaf1e4` via `0xea92ff`).
`+0x4d2`, `+0x4d3` and `+0xf79` have no writer during the pass, and the formation object is changed only by orders.
The one leader field rewritten during the pass is `+0xf7b` (each agent's own update: `0xe8f6b4`, `0xe8fced`,
`0xe88160`, `0xe89f10`), read by the wingman travel decision at `0xe918d5`.

## The snapshot (29 Oct 2026)

Before each pass is released, every managed agent's `+0xf7b` is copied into its allocation padding `+0xf88` (the
agent is a `0xf90`-byte object whose last field is `+0xf80`), and that one read's displacement is changed to `+0xf88`.
A wingman always sees its leader's pass-start value, and the jobs stay parallel. Copying needs an idle pathing thread,
which only the serial join proves: the read moves to the padding after the first joined live pass (that pass is
unchanged), and every later pass is preceded by a snapshot. Batch jobs report completion through a callback wrapper,
so the join also waits for the command-list splices that PathingBatchJob performs after releasing the barrier.
Pathing jobs make no RNG draws, so no thread RNG word is changed.

The agents walked are both batch vectors (`+0x180`, `+0x198`) and the not-yet-assigned list whose sentinel is at
`+0x178`. The receipt is portable: keyed by saved ID and summed, so the order does not matter. Agents without a saved
ID are copied like all others but only counted. With `native_gate_portable_created` a created agent is hashed by its
created ID. The walk keeps a positional cache of the previous walk (the same reuse rule as path determinism).

## Replaced by inline pathing (11 Nov 2026)

Pathing batch jobs now run inline on the pathing thread, in batch order (`native_gate_travel_determinism`). The
snapshot froze one read between agents, but another was left: in an eight-slot session a corvette and its five escorts
near a far start parted between two clients that had loaded the same save, at another tick each run (two runs of
two), and stayed equal in three runs of three with the jobs inline. The pass took 7.5 ms instead of 6.3 ms there.

## Sealed misses kept (5 Dec 2026)

The walk keeps `path_det_saved`'s sealed miss on its members too, as path determinism does.
