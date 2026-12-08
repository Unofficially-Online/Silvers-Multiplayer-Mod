# Travel determinism: history

The module: `determinism/navigation/travel_determinism.h` (before the move `lockstep_travel_determinism.h`).
Newest last.

## 2026-10-28: travel starts one pass apart
In a census experiment, the first event difference was a one-pass shift of StartTravelModeEvent (and
StopTravelModeEvent) for about 160 small ships at attention 2: of each client's one-sided ships, 93 of 95 and 63 of
66 posted the same event one pathing pass later on the other client.

The mechanism (X4 9.00). The Agent update (`Agent_UpdatePathing`) decides travel on a job thread: it queues Start or
Stop in the batch command list when its own waypoint flag (`+0xf7b`, rewritten every update) or its formation
leader's flags (`+0xf20` -> the leader Agent's `+0x4d2`, `+0x4d3`, `+0xf79`, `+0xf7b`) ask for it and the flight model
(vtable `+0xc8`) agrees; `+0xf40` throttles this to 1 s (travelling) or 5 s. The leader's `+0xf7b` is written by the
leader's own update in the same pass, usually on another job thread, so a wingman sees this pass's or the previous
pass's value depending on thread timing. RunPass queues one job per batch, from two call sites.

The fix runs those batch jobs inline on the pathing thread, in RunPass's batch order, with a job-thread TLS context
(game time 0, view 0, as a job thread never syncs its time and reads the published view) and a random key per batch,
so every read between agents sees one fixed order. Each batch's agent order (from its cursor, skipping the sentinel,
by saved ID) is hashed so the order can be compared between clients. Other job manager jobs are forwarded unchanged;
if inlining refuses, nothing has run and the job is queued as X4 would. It needs the serial pathing join and the
lifted pathing budget. The two patched words are 8-byte aligned words that hold the calls' displacements; other
modules' pins over RunPass see the original bytes.

## 2026-11-11: a session default
The parallel jobs with a travel snapshot (the default before) froze one read between agents; another one was left:
in an eight-slot session a corvette and its five escorts near a far start parted between two clients that had loaded
the same save, at another tick in each run (two runs of two), and stayed equal in three runs of three with the jobs
inline. The pass took 7.5 ms instead of 6.3 ms there (two X4 on one PC).

## 2026-11-26 .. 2026-11-29: where the pathing join's time goes
Measurement only (QueryPerformanceCounter): the MoveWorker's work before the release (`pre`), the wait for the pass
(`wait`) and the work after it (`post`: stamping, route drain); inside the wait, the pathing thread's time to its first
batch (`head`), from the first batch to the end of the last (`span`) and after the last batch until the join returned
(`tail`); the pre and post work by part. Sums over every pass are in the status; PATH_JOIN rows show a join of N ms or
more (`native_gate_path_join_rows`).

## 2026-11-28: path_parallel
With `native_gate_path_parallel` the queued batches are only recorded here and run from RunPass's barrier wait by
`path_parallel.h`, on the pathing thread and helper job threads, with the same results as the inline mode.

## 2026-12-02: both X4 builds. 2026-12-06: the path pass module pins RunPass whole and sees past these two words.
