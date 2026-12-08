# TLS: history

What was found, and why the code is the way it is. The module: `src/native/engine/x4/tls.h` (was `lockstep_tls.h`).
Newest last.

## 2026-10-29: X4's per-thread words
Every X4 thread owns three words the keyed modules care about:
- a thread RNG word: the state Random::U64State steps (Windows 0x14ddb30, Linux 0x1a48590), seeded by
  Random::SeedThreadState (0x14dd110, Linux 0x1a47fe0) from the time and the thread ID, so it differs per PC until
  the gate reseeds it;
- CurTime: the game time this thread sees, synced at the start of every MoveWorker iteration;
- a component view selector: MoveWorker and the Pathing Manager set it to 1 at thread start (`gate_tls_worker`).

On Windows they sit in the block of TLS slot 0 (the TEB's slot array at +0x58): the RNG word at +0x318, CurTime at
+0x300, the view byte at +0x314. On Linux they are in the static TLS of the ET_EXEC image (local-exec, fixed offsets
from the thread pointer): the RNG word at fs:-0x2720, CurTime at fs:-0x2728, the view dword at fs:-0x2620; glibc
keeps the TCB self pointer at fs:0. The Linux offsets are pinned through the code that uses them
(linux/gate_sites.h: thread_rng_seed, move_worker_run_entry, move_worker_frame_start) and the image's PT_TLS segment.

Module ports use these accessors instead of reading the TEB or %fs inline. The Windows modules still read the TEB
inline; only the Linux gate and the Linux branches of shared modules call the accessors.

## Touching another thread's words
A base is the calling thread's own. Another engine thread's words may be touched through its recorded base only while
that thread is parked at a frame boundary.
