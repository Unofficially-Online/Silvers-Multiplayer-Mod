# Sample profile: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/census/sample_profile.h`
and its parts in `sample_profile/` (native_gate_sample_profile, a measurement). How the sampler walks a running X4
thread, what it counts, and what changed in it.

## The sampler (1 Nov 2026)

Built for the attention study: frame timing says how long the simulation thread's frame takes, this says inside
which engine functions the time goes. A sampler thread, created at arming, wakes every period. While the gate is
active and has admitted a frame it suspends the simulation thread (the thread that armed, or the one the gate
adopts later in a snapshot boot; the sampler follows it and counts `retargets`), reads its context and walks up to
48 frames with RtlVirtualUnwind over the function tables it located at arming (X4.exe, the gate DLL and every module
loaded then). Every stack pointer is checked against the thread's own stack bounds (its TEB, read at each sample)
and the walk runs under SEH. Nothing that takes a loader, heap or gate lock runs while the thread is suspended.

Counted in fixed tables:
- mark k: samples with a frame inside engine function k (inclusive time), matched by the start of the function
  that owns the frame, cold fragments through their chained unwind data;
- inner: the innermost X4 code of the sample, the start of the leaf's function when the leaf is in X4, else the X4
  return address that called out (a wait, a gate hook, the CRT: `site=1`), the 64 largest as rows;
- leaf: X4, gate, another module, or unknown code (JIT, no module);
- step: the same, only for samples inside the simulation window (from the pathing kick to the next FrameTick wait,
  which the mass traffic wait hook closes).

It only reads, so no simulated value can change. The thread is paused while it is sampled (`pause_us`,
`pause_max_us`), a wall-clock effect like waiting for the relay. The known risk of any suspending sampler: an
exception during a walk is dispatched while the thread is suspended, so if that thread held the loader's
function-table lock (a module load) the process would hang. Every stack pointer is validated first, and `faults`
counts what still happens. The marks name addresses of the pinned build, which the gate checks at its start; a wrong
one would mislabel a count, never touch the game. `tools/dev/census_profile.py` reads the rows.

## Gate functions (26-29 Nov 2026)

`kind=gate` rows: the innermost frame in the gate DLL below the first X4 frame, flagged `calls=1` when it is not the
leaf (it waits, makes a system call or runs the CRT): the gate's own time per function, which the inner rows show
only as the X4 call site of its hook. The tool names them from an object file of the same sources.
`kind=gatecaller` rows: the innermost gate function (a leaf that calls nothing, such as memcpy or a hash, or one that
waits or calls into the system, such as a stack walk's RtlVirtualUnwind) and the first gate function of another
start that called it, then that caller and its own caller: a sample counts in two rows. The key is (callee's number
<< 24) | the caller's RVA; callees are numbered as they come, at most 255, and rows show them as `leaf=`. So a helper
such as `read_local` or `unwind_capture` shows who called it: who copies, who walks, and for whom.

## More marks (4 Dec 2026)

The step's serial chain by subsystem: the rest of UniverseFrameUpdate's phases (due events, PostEvent, the script
interpreter, cluster and sector Move, WaitAndSwapBuffers, BuildCache, the view cache publish, the release list) and
the region thread's pass (Run, removed fields, one store's pass, a cell's content, exclusion, a cell given up, a
store unloaded, a cell's zone).

## Builds (4 Dec 2026)

The marks and rows name X4 9.00 RVAs. A later build's addresses go through its map. Before 4 Dec the hotfix's own
RVAs were compared with the 9.00 marks, and only the functions in front of the first moved one (physics_step) ever
counted. Code the 9.00 image has no counterpart of counts as RVA 0.

## Spikes and other threads (29 Nov - 6 Dec 2026)

`native_gate_sample_spike_ms = S`: the samples of every step window of at least S ms become one row: tick, length
(its first sample to its last plus a period), per mark the samples inside it, and its three most frequent innermost
X4 functions or sites. Since 6 Dec each of the three also carries the stack of its first sample (X4 frames as 9.00
RVAs, the gate's as `g:RVA`, another module's as `name:RVA`, `?` for code in no module), which says who called the
hot code. `native_gate_sample_profile_thread` samples the region or the mass traffic thread instead; a window is
then one pass of that thread, so a slow pass the gate's join waits for gets its row. A shorter window's samples are
dropped. The stacks are innermost first: `stack0=` has up to 24 frames, `stack1=` and `stack2=` the first 12.
