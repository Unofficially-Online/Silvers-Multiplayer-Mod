# Actor all: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/random/actor_all.h` (before the move `lockstep_actor_all.h`). Newest last.

## 29 Oct: spawned ships parted in motion

The per-actor modules keyed only the registered fixture actors; every other ship drew from the calling thread's TLS
word (slot 0 `+0x318`). On the simulation thread that word is reseeded every frame, so non-fixture draws are
deterministic only while every earlier consumer of the frame drew identically (one extra draw shifts all later
ones). On the pathing JobThreads it is never reseeded and the batch-to-thread assignment changes every pass, so any
draw there is not reproducible at all. In a large spawn run the simulation word was equal on both clients to tick 60,
events and scripts too, yet 12 spawned ships differed in motion at the tick-60 capture.

Two umbrella scopes, each the outermost RNG scope of one ship's update:

- ship: Ship Move (simulation thread, the ship module's slot): the ship and its recursive child walk (weapons,
  navigation upkeep, attention and shape refresh of its parts) draw from
  `lockstep_seed(ACTOR_ALL_SHIP_DOMAIN, tick, portable ID, 0, ordinal, 0)`, ordinal = that ship's Moves in this tick
  (simulation thread only);
- agent: the complete pathing Agent update (JobThreads, the agent module's call), steering and steering-model
  construction included: `lockstep_seed(ACTOR_ALL_AGENT_DOMAIN, tick, portable ID, dt bits, 0, time bits)`. There is no shared counter on the job threads:
  (tick, ID, dt, time) is the call's identity, so a second update with equal arguments repeats the same stream
  (deterministic, merely correlated).

The portable ID is the ship's saved ID (agent `+0xef0` -> object) or, with portable created keys, its created ID. A ship
without one keeps the natural word (counted unmapped), as in its creation frame. Fallbacks with the same rule where
the umbrella is not open on the thread (counted; expected to be zero): steering update (model `+0x10` agent),
navigation upkeep (controller `+0x28` object) and weapon Move (the weapon's own ID), each with its own domain.

Fixtures are untouched: a registered fixture actor takes its module path as before, and any ship nested inside an open
fixture or umbrella scope (a docked ship moved by its carrier's walk) continues the enclosing stream instead of opening
its own, exactly as it did before. Off, nothing here runs; on, fixture keys and fixture streams are unchanged.

Cost per keyed call: two guarded 8-byte copies (no system call), one saved lookup (plus a created lookup under a shared
lock for created ships), one seed, the step count of the scope's draws and a few plain adds to the thread's own tally
shard; one call in 16 per thread is timed (time stamp counter). At every gate boundary the frame's per-path tallies are folded (keyed,
nested, unmapped, created, scopes with draws, draws, and order-independent keyset/drawset sums two clients compare
per tick). The status row gives per path the totals (keyed, nested, unmapped, created, drawn, draws, unknown), the
sampled self cost per keyed call, then for the last folded frame `<path>_last=keyed/unmapped/drawn/draws` and its
keyset and drawset sums.

The same day: scope rows (native_gate_actor_rng_rows), one per keyed scope that drew: in a long run the per-frame
draw counts of the ship path differed by one at two frames (664: client 1 one more; 902: client 2 one more), with
one ship scope per tick, and the rows named that
scope. And an observer of ship scopes for the draw watch (who writes a ship's word inside its scope).

## 4 Nov

The Linux gate keys every portable ship the same way: scopes, keys, tallies, rows and status are shared; the guarded
read, the thread's word, the agent's object offset and the hooks are the platform's own.

## 5 Dec

Inside the parallel pathing pass the agent's identity can come from the pass's own key stage (path_lean), with a check
mode that reads it the old way beside it.
