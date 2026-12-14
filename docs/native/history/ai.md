# AI: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/ai.h`. Newest
last.

## 2026-10-27: a bracket around fixture AI runs

AIDirector::Move runs every AI script through one direct call of ExecState_Run (the call returns to 0x106e3fb). The
gate rewrites that call's displacement (a 16-byte compare-and-swap over the call at 0x106e3f0) to a stub that jumps to
`ai_run`. From the ExecState we read its owner (a script value of type 0x66: the AIScriptContext, 0xa8 before the
value), then walk the context's entity and its parents to a registered fixture actor. A sample per actor and tick
keeps the script, program counter before and after and the thread's RNG word. No script or order is replaced. The
same day the bracket gained creation provenance, separate RNG tuple fields and steering lifetimes for the registry.

## 2026-10-27: one verified dispatch

For the NPC provenance (diagnostic only), a marker is live only around our exact call of the native interpreter and
can be consumed once, before the interpreter runs. Neither an arbitrary return address in the DLL nor a reused
ExecState is enough: the frame checks our patch, the caller address and the context's identity again. The adapter that
calls the original exactly once can be passed through any enclosing read-only observer.

## 2026-10-28: the RNG word inside the exception wrapper

The thread's RNG word is taken fresh immediately before the run. Its reader is a separate noinline function so that
MinGW's inline NtCurrentTeb stays out of a Clang SEH funclet; taking the word earlier, from the origin sample, would
change when the normal path selects it. An exception passing through restores a keyed word and closes the origin
scope.

## 2026-10-29: cheaper script names

The script-name decoder takes a reader with read_local's contract, so the per-script RNG's hot path can pass its
guarded direct read: that cut the cost of a scope about 30 times.

## Superseded: the AI RNG

native_gate_ai_rng keyed each fixture actor's AI run by tick, actor, script, call and program counter. The keyed
script RNG replaced it and it is excluded from the session defaults; native_gate_ai_diag still installs the hook,
which the radar and the interrupt hooks need.

## 2026-12-02: both X4 builds

Addresses map to the hotfix build through the build table.
