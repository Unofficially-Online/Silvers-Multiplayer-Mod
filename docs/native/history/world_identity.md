# World identity: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/world_identity.h` (before the move `lockstep_world_identity.h`).

## 2026-10-27: saved UniverseIDs observed during the snapshot load

Saved UniverseIDs identify loaded objects; runtime IDs and display codes are not portable identities, and objects
created after loading stay unknown here. The gate hooks the function that imports a component's saved ID during the
load (entry `0x79f720`, pinned 160 bytes, entry word swapped by compare-and-swap to a thunk). The wrapper calls the
original exactly once with the same arguments and result, then records runtime ID (`object+8`) -> saved ID. No engine
registry or simulation state is written.

Only the canonical `[0xHEX]` save representation is accepted (5..20 characters, lower-case hex, non-zero). A
successful native import with another representation fails this diagnostic closed (failures stop the gate, reason
72). Imports outside the load phases (boot phase 1..2) are counted as late and not recorded.

The table: open addressing over 4,194,304 entries (64 MB), at most half full: 2.1 million saved objects (a checkpoint
at tick 1200 of the seed snapshot imports 525,870), 256 probes from a 64-bit finaliser hash. The bounded index stays
allocated until the process exits: Lua diagnostics may query it after the stop, and an in-flight callback must keep
its storage.

## 2026-10-27: sealed at the first live frame

The only writer is the load-time import observer. At the first live frame (boot phase 3) the table is sealed under the
exclusive lock: from then on it is immutable, lookups read it without the lock, and a write is refused (counted). The
seal is read with acquire semantics; it was published under the exclusive lock after every earlier writer released it.

## 2026-10-29: portable keys of created objects

`world_identity_lookup` stays saved-only (non-zero means an imported object). `world_identity_key` is what a module
uses where it orders, keys or includes an object by identity. Without native_gate_portable_created it is exactly the
saved lookup (class SAVED or NONE), and every consumer behaves as before. With it, an object without a saved ID but
with a created identity (world_created) has class CREATED and its created ID.

The total order of every ordering consumer is (class, ID): SAVED (0) by saved UniverseID < CREATED (1) by created ID
< NONE (2) by the consumer's own local fallback (runtime ID or native position). So saved objects keep their keys and
their order relative to each other, and created objects take the place among the unportable entries they had before,
sorted by a portable ID. Created IDs carry bit 63 and X4's saved IDs lie far below it, but consumers compare the
class, not the bit.

Timing: a created ID is assigned at the gate boundary after the frame that created the object (main thread, MoveWorker
joined). During its creation frame an object is NONE on every client and CREATED from the next frame on; the table
changes only at that boundary, identically on every client, so the switch itself is deterministic. A NONE decision in
the creation frame is as portable as the consumer's fallback (natural RNG stream, native order). Consumers that cache
a lookup compare `world_identity_generation()`, which changes whenever the created table changes (0 while the
portable keys are off: the saved table never changes after the seal).

## 2026-11-01 and 2026-11-04: a hot joiner's imports

A joiner's load imports the save's IDs too: they are noted for the joiner's runtime IDs (join_ids), and while a join
import is active the joiner records the session's portable key for the save's ID instead (a saved ID of the session's
boot snapshot as here, a created ID in the created table, nothing for an unportable object).

## 2026-11-26: per-thread caches of the sealed table

Once sealed, runtime -> saved (or none) is a fixed function. The busiest askers (on the pathing thread the order hash
and the agent RNG key of each of about 10,000 agents every tick, on the MoveWorker the walks) read a few hundred KB of
their own instead of a random line of the 64 MB table each time: 16 slabs of 65,536 entries (1 MB each; about one ID in
eight of a 10,000-agent pass shares a line). A slab is read and written by its own thread only; a thread takes one at
its first lookup after the seal, threads after the last slab ask the table. A slab holds for one seal of one table of
one size; a write (tests: a table reset and filled again) turns the caches off until the next seal.

## 2026-11-27: a sorted reverse index

Saved ID -> runtime ID: the table is keyed by runtime ID, so before this every call walked all 4,194,304 entries. The
UI replay's fleet receipt asked it for every fleet ship every tick: with 20 ships, 84 ms of every tick inside the
probe, 66% of the MoveWorker's samples. After the seal a sorted copy (saved, runtime) answers by binary search with the
same answer as the walk (the one runtime ID with that saved ID, 0 when none or more than one), built once per sealed
table at the seal, 16 bytes an entry. `world_identity_runtime_of` (gate.runtime_of) keeps the walk's own answer: the
first entry in table order, so with several matches it still walks. Counters: rev builds, hits, walks, build time.

## 2026-11-28: prefetch

The parallel pathing pass prefetches the calling thread's cache entry ahead of the lookup, so its cache misses
overlap (no state changes).

## 2026-12-02: one gate for both X4 builds

The entry, its pin and the swap go through the build table (`X4P`).
