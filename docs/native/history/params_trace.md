# Params trace: history

The module: `src/native/engine/diagnostics/traces/params_trace.h` (was `lockstep_params.h`).

## Why it exists
Before the flight parameter builder could be rescheduled, every caller of it had to be known. The trace wraps X4's
OnUpdateEngineParameters, which fills one of the three parameter slots of a ship's navigation controller, and
records for each fixture ship and step: the caller, which slot, the thread's RNG before and after, its game time and
view selector, the 24 values written and the mode bytes.

## Entry patch
The entry is replaced by a 16-byte compare-and-swap that keeps byte 15, the first byte of the next instruction. The
trampoline executes exactly the first 15 complete prologue bytes and needs an unwind entry (thunk_unwind slot 320).
