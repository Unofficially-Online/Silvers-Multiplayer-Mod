# World values: history

What the values trace copies, and why it trusts only stable copies. The modules:
`src/native/engine/diagnostics/world_trace/world_values.h`, its hooks `world_values_hooks.h`
(`world_values_hooks.md`) and its Lua surface `diagnostics/world_trace/lua/world_values_lua.h`. Newest last.

## Typed early outputs (28 Oct 2026)

The world action trace showed which load-time script actions ran and their RNG words. To see what they produced,
two X4 functions are hooked: the script variable assignment (`0xcc6710`, called by the actions' Execute) and the
store of a find's result (`0xd2ab50`, FindComponentAction). Every call inside a traced action records the action
it belongs to, the caller's return address (it must be one of the known call sites of that action kind), the RNG
word, program counter and flags before and after, and the phase sample. Each action kind has its Value at a fixed
place in its node (GetSafePos `+0x1b8`, CreatePosition `+0xf8`, SetValue `+0x28`, the find's declaration `+0xf0`).

A Value is 16 bytes: a tag and a payload. Tags 0..9 are numbers; `0xa` a component (its runtime ID, which must map
to a saved ID); `0x63` a counted position object whose three floats at `+0x20` must be finite. Anything else is
refused. A find's candidate vector is copied with every component (vtable, runtime and saved ID, one more byte),
twice, and must be equal both times; it must not change across the call.

## Nesting and the candidates (28 Oct 2026)

A find stores its result by assigning it, so an assignment inside a find must name that find, its declaration and
its vector, and the assigned component must be one of the candidates before the call. The values are borrowed: the
module never keeps, evaluates or reference-counts X4's Values, and never reads the Value after the original has run
(the full RAX is returned to every caller). The FindComponent RNG experiment (determinism/random/world/
world_find_rng.h) runs the store inside its own wrapper through `world_values_candidate_call`.

## Rows (28 Oct 2026)

`WORLD_VALUES_EVENT` is one observed call (assignment or find result): its parent action, the candidate it nests
in, the order of entry and exit, the caller's RVA, the result, the thread's RNG word, program counter and flags
before and after, and the four raw arguments. `WORLD_VALUES_VALUE` holds the copied value (its tag, raw bytes and
payload, the component's runtime and saved ID), the find's declaration bytes, the optional component before and
after, and both candidate vectors' bounds. `WORLD_VALUES_PHASE` is the phase sample before and after. A find adds
one `WORLD_VALUES_ARRAY` row per candidate before and after.

## Unknown owners (28 Oct 2026)

An action whose owner could not be resolved is sampled by the unknown owner capture (diagnostics/world_trace/
world_unknown.h) and exported here: `WORLD_VALUES_UNKNOWN` (why, the raw tag and value, the guard and phase) and,
for each sample, `WORLD_UNKNOWN_IDENTITY` rows of the copied ancestry, within fixed read, byte and hop limits that
the status states. `tools/dev/native_world_unknown_identity.py` reads them.

## Cursors kept over a reload

A loading-UI reload starts the probe's Lua state again, while the native trace keeps its records. The probe asks
for the three export cursors once (`world_values_cursors`) and goes on from there, so no row is exported twice.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
