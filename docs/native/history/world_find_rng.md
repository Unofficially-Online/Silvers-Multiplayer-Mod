# World find RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/world/world_find_rng.h`
with its parts `world_find_rng_config.h` and `determinism/random/world/lua/world_find_rng_lua.h`. Newest last.

## 28 Oct: the experiment

An exact, scoped experiment on one script draw of the pinned fixture snapshot (`WORLD_FIND_SNAPSHOT`). It adds no
patch site of its own: it rides the world values trace's hook of FindComponent's assign. FindComponentAction::Execute
(`0xb87a30`) collects the candidates and then picks one of them with the thread's script RNG word (TLS `+0x318`, a
PCG step) at the assign call (`0xd2ab50`, the call at `0xd2ad67`). The experiment sets that word to a seed derived by
SHA-256 from the snapshot, the saved pilot, the saved order and the action's place in its script, for that one call
only, and proves three things in its receipts:

- the pick is the candidate the keyed word selects (`assigned == candidates[step(seed) % 4]`);
- the word after the call is exactly one PCG step past the seed (nothing else drew in between);
- the caller's word is restored on every exit, including an exception unwinding through the call (`__finally`).

X4's assign is called exactly once and its whole return value is kept. Only the TLS word the scope owns is touched
during abnormal cleanup; a write fault there is contained and the original exception keeps propagating. A failed
check or store before the write never authorizes a restore. If the aligned store completed but its read-back
faulted, the `__finally` still owns the restore of that exact saved caller word.

## Identity checks

The order is identified twice, before and after the call, by reading the script context (vtable, context ID, the
entity's runtime ID mapped to its saved ID, script version 10, the program, the order, its state and its back link
to the context) and the order registry slot (an AutoIDMap: an 18-bit slot, eight banks of 2^15 slots, three objects
per 32-byte group, a 16-bit generation per object). The read is the read-only equivalent of the registry lookup
`0x33d420`: it also returns the slot's occupied flag and generation, so a second read rejects a generation or
occupied change and not only a reused pointer.

The import map's key (global `0x31c2de8`) is a saved ORDER ID, not a universe ID; the module walks that map without
calling any X4 function. Saved script 38361 is decimal manifest metadata, not a native context ID.

## The third wait composition (28 Oct)

`FIND_COMPONENT_RNG_2` composes the pick with three keyed import waits (two traders' `move.idle` and the patrol's
wait) of the world wait RNG experiment; the versioned composition is a separate selector, not a relaxation of the
first one (observe or intervene).

## Configuration rules

The Lua wire carries no 64-bit numbers as Lua doubles: the manifest is a fixed text selector and every 64-bit value
is checked against the value the gate derives itself. Public manifest validation supplies every field explicitly
and refuses every other selector or guard. The same-session prerequisites are shared by the first install and a
read-only retry from the UI; they take no lock of the parent traces and do not interpret their aggregate unknown
coverage. A retry only re-checks a healthy, identical configuration; it refuses after any failure.

Before the experiment arms, seven code pins and the order class's vtable entries and RTTI names
(`.?AVOrderIDBase@U@@`, `.?AVAIOrder@AI@@`) are checked once.

## 2 Dec

Moved onto the build table (X4P) with the rest of the gate for the X4 hotfix of 2 Dec.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
