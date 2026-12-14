# Rotation rejection record: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/rotation_rejection.h`
(before the move `lockstep_rotation_rejection.h`). Newest last.

## 2026-10-28: passive evidence of the first refusal

When the Windows Euler import refuses a saved rotation it falls back to X4's own result, and a counter alone does not
say which check failed. This module keeps the first refusal of the boot: the stage of the import (admission, the
guards, capture, lifetime, class count, evaluation, replay, plan, publication, the original call, an unwind), the
predicate that failed, and for the predicates with one scalar on each side the actual and the expected value. Compound
checks keep their context but mark the operands unknown, so a reader never takes a placeholder for a measurement.

It is passive by design: no second read of the source memory, no X4 call, no retry, no acceptance decision and no
output write live here. Every read the import makes goes through `rotation_observed_read`, which copies the bytes into
the trace of the call in progress; the trace lives on the hooked thread's stack only while the recorder is on
(`rotation_tail_observed` keeps it off the ordinary path's stack). Publishing the first record and its completion
(did X4's original return, did it unwind, the counts after it) needs `rotation_lock`. The record survives the stop so
it can be read afterwards.

The mode is bound once per boot: -1 is unbound; the first `rotation_rejection_enable` or `rotation_native_config`
fixes 0 or 1. A later request for the other mode, or after the import is configured, is refused.

## 2026-10-28: reattach stays passive

After a UI reload the Lua side may enable the same mode again; the acknowledgement reads no X4 memory, changes no page
protection and leaves the record as it was (the test counts reads and protection calls before and after).
