# World position RNG: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/random/world/world_position_rng.h` with its parts `world_position_rng_config.h`,
`world_position_rng_pins.h` and `determinism/random/world/lua/world_position_rng_lua.h`. Newest last.

## 28 Oct: the experiment

The second step after world_find_rng: the same patrol order (`order.fight.patrol`, the action at index 215 of its
program) creates a random position. CreatePositionAction::Execute (`0xbe0ba0`) evaluates the position through the
outer evaluation (`0xc6f7b0`), EvaluateRandomRange (`0xc58da0`) and the sampler Random::WithDistribution
(`0x14ddd10`), which draws Random::FloatRange (`0x14ddc90`) from the thread's script RNG word (TLS `+0x318`).

The experiment sets that word to a keyed seed (SHA-256 over the snapshot, the saved pilot and order, the action and
the expression's inputs, the MXCSR and x87 control words) for the one sampler call. Existing X4 code computes every
output; raw position observations are never rewritten. The receipts prove: the word after the call is three PCG
steps past the seed, the CRT math flags were unchanged, the identity read before equals the one after, and the
caller's word was restored.

Inside the sampler the experiment checks X4's frame: the maximum at `+0x78` and the scratch value at `+0x178` of
the sampler's stack slot, and the two CRT math flag words, before and after.

## Restoration rules

Both the store and its read-back are guarded by structured exception handling. The caller marks the attempt and the
restoration debt FIRST, so a partial or uncertain write cannot escape the `__finally`. Abnormal cleanup reads no X4
object and no unwound frame: it only reads and restores the TLS word the scope owns.

## Locks

`world_find_lock`, `wpr_lock` and the world position module's `wp_lock` are never nested. The copied anchor and the
find receipt are immutable once complete; later checks still reject a changed identity.

## Configuration

The selector is fixed text with one explicit dependency composition (1 or 2, as world_find_rng's). No Lua double
carries a seed or any other 64-bit value. The configuration binds to the session (image, thunk, boot time and
options, slot, port, token, snapshot digest, the find and action manifests) and every later check compares the
binding. It also requires world position's four patches in place with their patched bytes.

## Pins

The pins come from an independently reviewed bounded path: the functions above, sinf and the sincos bodies, five
calls inside the outer evaluation, and the read-only constants and tables they read. World position's own patches
inside a pinned range are compared with their patched bytes and hashed as X4's original bytes.

## Test seams

`WPR_RUNTIME_PINS` (the pin check run inside the scope) and `WPR_NATIVE_STORE` (the guarded store of the word) can be
replaced by the module's own test before it includes the gate.

## 2 Dec

Moved onto the build table (X4P) with the rest of the gate for the X4 hotfix of 2 Dec.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
