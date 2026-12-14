# Script RNG hooks: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/md/script_rng_hooks.h`. Newest last.

## 2026-10-28: no new thunk
The script RNG's scopes ride on hooks the gate already owned: ExecState_Run's entry (npc_rng.h, installed here when no
NPC option did), the run range and the AIScriptContext event slot (interrupt.h, both from native_gate_interrupt_diag).
Two more entries need no thunk, only a pinned swap of a vtable data pointer: MD::Cue slot 565 (a 5-byte tail jump into
MD::Cue_CheckConditions: event-driven cue conditions) and AICallStackContext slot 565 (the global interrupt handler
conditions of a context's call stack). CheckConditions is also called directly by MDScheduler_Update (timed checks),
Cue_EnterWaiting and Cue_RaiseCueEvent (signal and activation listeners); script_rng_md.h scopes those.

Arming is once at boot, before the load, and idempotent on a loading-UI reload with the same values. It needs the
interrupt and nested action hooks and the world identity map. Key mode refuses the other script RNG writers (the AI,
interrupt and NPC RNGs); the boot-phase bit refuses the boot RNG anchor, because an anchor written inside a keyed scope
would be undone by its restore.

## 2026-10-29: caches and options
The status row gained the cache hits and misses, self-time per tick, created-ID counts and the options.

## 2026-11-09: the hot joiner's NPC events
While a hot joiner is between its load and its admission, an MD cue does not hear the "NPC created" event keyword set
by the join (native_gate_join_mute_load_npcs, a join default): the check is skipped and the cue stays waiting.

## 2026-12-02: both X4 builds
The vtable entries and pins map to the hotfix build through the build table.
