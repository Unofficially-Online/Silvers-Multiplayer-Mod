# NPC RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_rng.h`.
Newest last.

## 2026-10-27: an isolated hypothesis

NPC speech and use cases drew from the thread's RNG word in an order that differed between clients. The hypothesis:
key the selection RNG of each named MD execution by cue name, program shape, position and its call count in the tick,
before X4's interpreter runs, and restore the caller's word afterwards. It is no stable identity for duplicate cue
instances and cannot repair different scheduling; full named actions stay strictly compared. It was split from the
speech observers so that observing never changes a draw, and the trigger diagnostics were made independent of it:
the experiment's boot option bit alone never enters the trigger observer (a routing test keeps it so).

## 2026-10-27: the interpreter entry hook

The entry of ExecState_Run jumps to a thunk; the pilot watch and the provenance frames ride on the same entry. The
whole original function is pinned, including the action call that `nested_action.h` rewrites: its original word is put
back into the copy before hashing, so no foreign patch is accepted.

## 2026-10-28: the script RNG's scope

The per-script RNG (`md/script_rng.h`) encloses every run of this entry (scope SR_EXEC); the script RNG installs the
hook itself when no NPC option did. That is how the hook runs in every session today.

## Superseded

The keyed script RNG keys every script owner; native_gate_npc_rng is excluded from the session defaults.
