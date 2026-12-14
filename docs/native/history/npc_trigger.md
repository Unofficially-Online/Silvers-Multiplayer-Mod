# NPC trigger: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_trigger.h`.
Newest last.

## 2026-10-27: fixture-owned trigger paths

To key NPC draws by what caused them, the observer builds a candidate identity without writing any RNG. Each fixture
interrupt becomes a cause, keyed by tick, actor, script, position, range, event and mode. A cause whose event arguments
are not zero needs a separately pinned decoding and is marked as such: zero bytes are exact observed data, not a claim
about their value type. Each named MD execution under that interrupt becomes a path, keyed by its cause, its parent's
key, which visit and child it is of its parent action, that action's program, position, type and function, its cue,
its own program and position, and its caller. A fixture cause or path is a candidate identity only, conditional on
independently matching parent interrupt and instruction traces.

Identical repeated causes and ambient cue instances are explicitly unresolved. Only the fixed fixture's actors 1..12
are keyed; a dynamic slot is never hashed silently (a later integration could use the actor RNG identity once role and
creation binding are proven). The identity (fixture_trigger_v1) is a diagnostic of this Windows build: caller, type and
action image offsets and the program hash's vtable offsets are not cross-platform identities, and a semantic RNG mode
would need canonical mappings of native operations.

On another thread the UI-owned cue name cache is not touched: an unknown read or any MD context there counts as
missing coverage.

The trigger diagnostics were made independent of the NPC RNG hypothesis, and the provenance capture was added to each
execution the same day.
