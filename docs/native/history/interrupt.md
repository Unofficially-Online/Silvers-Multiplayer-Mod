# Interrupt: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/interrupt.h`.
Newest last.

## 2026-10-27: trace of AI interrupts

X4 runs the interrupt handlers of an AI script through one function that runs a range of an ExecState's program (the
run-range entry), and delivers script events through AIScriptContext::HandleScriptEvent (vtable slot 565). The trace
jumps from the run-range entry to our observer and replaces the vtable entry with ours; both call the original. For
each run of a registered fixture actor it records the event, both typed arguments, the context's flags before and
after, the script, the program range and mode, the result and the thread's RNG word before and after. Native events,
arguments and interpreter decisions are not replaced.

The NPC trigger, pilot and provenance observers and the instruction trace (`interrupt_step.h`) were added in the
following days and nest inside these runs. The shared pinned caller provenance (`interrupt_origin.h`) names which X4
call started a run.

## 2026-10-27: shared thunks

The jump goes through a thunk pair holding the relocated first bytes (`mov rax,rsp; mov [rax+0x20],rbx`). Shared
thunks are sealed before the main hook is published.

## 2026-10-28: exception unwind and keyed scopes

A native exception passing through a run closes the sample, restores a keyed RNG word and aborts the origin scope. A
stop during the call clears the keyed flag; the scope counts as keyed all the same. The same day the per-script RNG
streams (`md/script_rng.h`) took their scopes around every observer here, and the boot RNG anchor experiment hooked
the first script run and event.

## 2026-10-30: never fatal

Observer failures became counted faults (`interrupt_faults.h`). Only the keyed interrupt RNG
(native_gate_interrupt_rng) still stops the gate on a failure, because a keyed draw that went wrong would split the
clients. Play sessions (native_gate_play_mode) take no samples unless that keyed mode is on.

## Superseded: the interrupt RNG

native_gate_interrupt_rng keyed every interrupt run of a fixture actor by tick, actor, script, sequence and range.
The keyed script RNG replaced it for every script owner; it is excluded from the session defaults.

## 2026-12-02: both X4 builds

Addresses map to the hotfix build through the build table.
