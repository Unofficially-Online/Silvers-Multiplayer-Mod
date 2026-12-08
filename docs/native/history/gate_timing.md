# Gate timing: history

The module: `src/native/engine/core/gate_timing.h` (was `lockstep_gate_timing.h`).

## What the parts mean
- wait: waiting for the relay's permit. frame: X4's own FrameTick. outside: everything else until the next tick.
- pre: the gate's own work from its entry to the permit wait (checks, created identities, the mass traffic, octree
  and region joins). created and join are parts of pre; outside minus pre is the engine and the UI, probe included.
- checks: entry to the end of the per-tick module checks. capture: after the joins to the permit wait (frame-ready
  and capture calls, the report's text).
- pace: the hold before FrameTick (native_gate_tick_hz); wait and frame do not include it.
- hash_calls, hash_kept, hash_hashed, hash_full: hash_ok's calls, those passed by a kept copy, those hashed, and
  passes not kept because the table was full.

## Read counter
Every read_local is one ReadProcessMemory system call (about 0.3 us offline). The counter runs without a lock on
every thread, so it is approximate under contention.
