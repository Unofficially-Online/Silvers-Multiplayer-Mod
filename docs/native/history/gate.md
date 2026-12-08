# Gate: history

The module: `src/native/engine/core/gate.c` (was `lockstep_gate.c`). Design: docs/ARCHITECTURE.md; overhead:
docs/OVERHEAD.md.

## The frame admission (27 Oct 2026)
An opt-in X4 9.00 Windows pre-FrameTick admission, separate from the older network DLL. MainMessageLoop has joined
MoveWorker before it calls FrameTick, so networking stays alive here while the simulation and UI threads are idle. It
gates frames, not every asynchronous engine worker; world equality is checked separately (digests at the relay). No
executable bytes or files change on disk. The redirected call goes through the thunk page, allocated within rel32
reach of the call site.

## Wire protocols
Protocol 2 (two 8-hex commands) stayed the default; protocol 3 (2..8 clients, blob proposals) is opt-in through
x4gate_wire before start or boot. Side features that bind two players (docking, construction, GetUp, portable) need
the protocol 2 pair. Protocol 4 (a permit window of k ticks over the protocol 3 input wire, opt-in through
x4gate_lookahead after x4gate_wire) and 5 (adaptive) followed (lookahead.h, adaptive.h).

## Snapshot boot
The snapshot boot owns the fixed dt itself: the older fixed-tick Lua owner could not survive a UI-state reload, so
the two are never combined. Phases: 0 menu, 1 load requested, 2 loading observed, 3 first live frame admitted. In the
boot the MoveWorker thread is adopted as the UI thread (its view selector is 1) at the first admitted step.

## Fixed dt
FrameTick takes a fixed dt when its movie-capture flag is set. The gate turns the capture branch into a two-byte nop
and writes 1/hz into the capture frame-time word, by compare-and-swap and only while the word is still its own. A
foreign owner of the branch or the word is never overwritten.

## The serial pathing pass (ordering experiment, then a default)
The MoveWorker still computes its own movement, and X4's late join still applies queued orders and swaps state
buffers. The gate waits for the pass before the universe and AI updates can race its reads, and puts back exactly
the one completion token it consumed, for X4's own join to consume later. While a pass is open (from its release to
its join) a thread other than the MoveWorker and the main thread that runs code is taken for one of the pass's batch
jobs; the warp and tempzone modules use that attribution only.

A test-only option seeds the MoveWorker's thread RNG word per admitted frame. It does not seed the pathing, region
or traffic threads, nor any object's own RNG state.

## Busy saves (4 and 5 Dec 2026)
The bound from the gate start to the end of the save load was 120 s, too short for busy saves (a 38-hour and a
338-hour save took longer on a loaded PC); it is 600 s now. The gate stops at the first boot frame past it (reason
26), and the load-time keying modules (world_wait, world_queue, world_action, world_position) take it as their elapsed
bound beside boot phase 2 with no step issued. A call past the bound is always followed by that stop, so the clock
alone never decides whether a load-time call is keyed. A busy save's first Gravidar pass makes every contact at once
and took over 1 s on a 38-hour save, so the first 300 steps after a load wait up to 30 s. A hot joiner's first steps
follow its own load, so the same allowance runs from its save tick (a busy save's joiner stopped at its first step
after the load, 5 Dec: the first Gravidar pass after its load timed out).

## Check turns (6 Dec 2026)
The ten modules whose per-tick checks read the most code (0.45 of the 0.62 ms of all checks on 9.00, 1.2 of 1.75 ms on
the hotfix before its address memo) check at every 16th gate tick, each at another one: half a second at 30 Hz.
Every other check, every failure counter and the gate's own sites stay on every tick. native_gate_check_turns = 1
checks all of them at every tick, as before (the measurement's "before").

## Kept pins (3 Dec 2026)
The per-tick checks hashed the same pins every tick (about 1.1 ms of the main thread's pre-step, the MoveWorker
parked). A pin whose SHA-256 matched keeps the bytes it hashed, keyed by where they were read, their length and the
expected digest; a later check whose bytes equal that copy passes without hashing. Exact: equal bytes give the same
digest; any other bytes are hashed as before and fail, and a kept copy is never replaced. Only passes are kept: at
most HASH_KEPT_SLOTS keys, pins up to HASH_KEPT_BYTES, and no new copy once the copies hold HASH_KEPT_TOTAL bytes.

## Original bytes for other modules' pins
While a floating-point or other patch is in place (the exact-reciprocal windows, the portable-math and decimal entry
jumps and many more), reads through hash_ok, read_local and sample_read see X4's original bytes, so other modules'
pins over those functions keep passing in either arming order. The patching modules read their own bytes raw. Every
site the unpatchers put back is an instruction or a call's word in X4's code, so a read wholly outside X4's
executable sections (heap objects, globals: thousands a step, about 0.6 ms of the MoveWorker's step on 3 Dec) needs
no unpatching; the span comes from the image's own section headers, once, and an image without headers (a test's
synthetic one) keeps the whole image. A new unpatcher of a data site (a vtable slot) would need the whole image again.
Only the coverage marks keep their own test.

## Digest of the declared state
gate.sha256 hashes the probe's declared state every tick (about 16 KB in the play configuration): pure-Lua SHA-256
took about 4 ms per tick without the JIT, BCrypt about 7 us.

## Closing the window while the gate waits (4 Dec 2026)
A player closed the window while the game waited for a dropped peer, and it closed only after the relay's drop. The
gate's waits now also stop (reason 6) on a close request still in the queue: WM_QUIT, WM_CLOSE, the taskbar's Close,
a click on the close button, or Alt+F4. The messages are peeked, never removed: X4's main loop gets them all.

## Fast reads (30 Oct 2026)
Small reads of X4 memory by a guarded copy (about 1 ns) instead of ReadProcessMemory (about 255 ns, 10 to 15
thousand per tick in the play stack, most of them on the pathing workers). A fault costs about 1.2 us instead of
0.2 us and fails the read the same way. Large reads, such as another thread's stack with its guard page, stay system
calls. The probe's per-tick samplers (about 1,300 reads a tick) always use the guarded copy; clang's __try covers
faults only inside calls, so the copy goes through an opaque function pointer. It became a session default.

## A hot joiner catches up unpaced
A joiner before its handover replays the session's past: it holds nothing, so it closes the gap as fast as its PC
steps. Paced, it could never gain on the session, and the handover paused everyone for as long as its load took
(70 s in one run). The pace starts anew at its handover.

## Coverage of the hotfix's .text (5 Dec 2026)
The coverage marks took .text's end from 9.00's size; the hotfix's .text is 0x170 bytes longer, so its last bytes
counted as outside. The span now comes from the running image's section table.

## Player slots' controllers
Stock slots 2..N give their PlayerControllers a private vtable copy (players/slots/pilot_slots.h). Readers that
identify a controller by its vtable map a copy to the stock PlayerController one; readers of a ship's state accept a
copy, never a stock PlayerController, which is the local player's own controller. A slot's PlayerController derives
from NavigationController, so the sampled fields (the banks, the Agent, the refresh) are the same ones.

## The sampled actor row
With canonical shields (native_gate_world_hash_shields) the sampled row reads a shield as the census does: a recharge
complete at this thread's time is value = max, time = 0. The stored fields are not kept in step: a shield bar on one
client's UI rewrites them there alone, and a hot joiner's state writes the canonical form. Before, a joiner's full
shield of a fixture actor read time 7.06 on the session and 0 on the joiner, so the digest's sample part differed
from the first step after the join on. An NPC switches to U::Path::LinearFlightControlModel in some flight states,
so the row names that model too. The remaining navigation state holds references, flags and padding: it is a
diagnostic, never part of the portable digest, captured to tell late waypoint publication from physics drift. The
thread RNG word in gate.poll is observation only: the UI runs on the MoveWorker there, and that stream is not all of
the engine's RNG state.

## The process's exit
DllMain at the process's end (ExitProcess, not a FreeLibrary) writes the crash note's last line with the asking
thread's chain, and nothing else.
