# Job RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/job_rng.h`.
Newest last.

## 28 Oct: draws per frame differed with the same seed

A census showed that the simulation thread, adopted from the JobThread pool (about 40 threads; start RVA `0x1a1b9a4`,
Runnable XLib::JobThread::Run `0x14bbff0`), made a different number of RNG draws per frame on two clients even with
an identical per-frame seed: jobs land on different workers run to run, so the TLS RNG stream (TLS slot 0 `+0x318`) a
job body draws from depends on which worker ran it and in which order. The whole job layer is one choke point.

Every job is submitted through JobThreadManager::QueueJob `0x14bc2d0` as
`int QueueJob(mgr, void *callback, void *payload, unsigned cat, unsigned prio)`, which pops a free job ID, copies the
0x98-byte payload to slot + 0 (slot = mgr + 0x5b8 + id * 0xb8), stores the callback at slot `+0xa0`, the category at
`+0xac`, the priority at `+0xb0`, marks slot `+0xa8` ready and releases the pool semaphore. The sole dispatch is
XLib::JobThread::Run's `call [slot+0xa0]` (rcx = slot, rdx = per-worker scratch); the barrier/flush drain reuses the
same field. Jolt's own ready jobs run inline on Jolt threads and never reach QueueJob, so they are out of scope.

The hook: QueueJob's entry jumps to thunk slot 3968. For each submission in an admitted frame a stable key
H(submit tick, callback RVA, category, per-callback submission ordinal, inner body RVA) is derived, the callback is
replaced by the gate's wrapper (`job_rng_exec`), and the real callback is kept in the slot's unused gap `+0x98` (the
payload copy is [0, 0x98)). The worker calls the wrapper, which finds the real callback there, writes the key into
the executing thread's word ('key'), runs the body, restores the word (also on an exception) and records a row.

Race: QueueJob releases the semaphore before it returns, so a worker could run the job the moment it is queued. The
manager's critical section (mgr `+0x540`, the one a worker takes to pop) is held across QueueJob and the side-table
write, so no worker pops the job before its record is in place. This is done only while at least two free slots
(`JOB_FREE_FLOOR`; the free count at mgr `+0x5b0`) exist, so QueueJob cannot take its full-table wait
(SleepConditionVariableCS) while the lock is held. The ordinal is stable only when a single thread submits a given
callback within a frame; a second submitter thread for that callback in the same tick fails closed (the job runs
unmodified, counted).

'observe' substitutes and records the natural entry and exit words without touching the RNG, so draws per job can be
counted offline (PCG steps from the seed word to the exit word) and diffed by key across clients with no change of
behaviour. It stayed off by default; restore unpatches the entry, and jobs in flight still drain safely through
`+0x98`.

It is armed once at boot, before the load, like the boot RNG anchor; a loading-UI reload that reruns the probe's
configuration with the same mode is accepted. Rows are read one per call (never one huge line per tick): the probe
walks absolute indices until nil, and an evicted row reports `evicted=1` so the walk goes on.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
