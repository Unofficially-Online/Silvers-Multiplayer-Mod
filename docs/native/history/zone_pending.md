# Zone pending: history

The module: `src/native/engine/determinism/physics/zone_pending.h` (before the move `lockstep_zone_pending.h`). Newest last.

## 2026-11-17: found with every zone at high attention
With every zone at high attention, the runtime-ID parts of two clients' digests differed for single ticks
(allocation counts 6 to 14 apart, equal again a tick later), always through one stack: `U::Destructible::CreateBody`
called from the zone code (`0x841060`, `0x83ed8a`) under `UniverseFrameUpdate`. Both clients made the same bodies, a
tick apart; later such a session parted for good.

## The mechanism (X4 9.00, read from the code)
`UniverseFrameUpdate` calls the pending pass (`0x83e960`) once a frame (Zone slot 921 calls it too). The pass has
two halves, each behind `TryEnterCriticalSection` on its own lock. The first hands back what a list holds and posts
an event for each zone of an array; the second releases the body records of a list and then walks the zones that
wait for their physics bodies (`0x841110`, `0x840fd0` -> CreateBody). A half whose lock another thread holds at that
moment (the threads that put finished work on those lists) is skipped, and its zones wait for the next frame. Whether
the lock is free is a matter of microseconds, so two clients build the same bodies in different ticks. A played
session rarely has anything waiting there; a session that raises a thousand zones has something every tick.

## The fix
Both lock calls go through a stub. On the simulation thread of a running session, in the frame's own call (return
address in `UniverseFrameUpdate`), a busy lock is waited for, so both halves run in every frame on every client. Any
other thread keeps `TryEnterCriticalSection`. What the lists hold when the frame gets there is still the other
threads' business (not looked at here); the walk of the waiting zones is the simulation's.

## 2026-11-17: never wait without an end
The first form waited for good. In a session with ten phantom players both clients stood still at tick 3191: Zone
slot 921 had called the pass from an AI script's LaunchDeployableAction through an attention change, with the first
lock already held, and the second lock was held by a spline worker (SplineFlightControlModel) that did not let go.
X4's own try steps over the half there. So a call from anywhere but the frame asks as X4 does (`nested=`), and the
frame's wait gives up after `ZPEND_WAIT_MS` and steps over the half as X4 would (`lost=`, a watched counter: that
half may then run a tick apart on two PCs, which is what X4 does anyway).

## How the sites are patched
The sites are six bytes (`call [rip+disp32]`) and the first one crosses a 16-byte block, so only the first five
bytes are swapped (one compare-and-swap of a block) for `call stub`. The stub reads who called the pass (its return
address: seven pushes and 0x20 bytes above the body's stack pointer at both sites), moves its own return address one
byte further, past the sixth byte, and jumps to the wrapper. It fails closed: the pass is pinned, both sites must be
`call [rip+disp32]` to the import, and the frame's call must be `call` the pass; a build that differs keeps X4's calls.

## 2026-11-18 and 2026-11-19: the stub's place on the near page
The stub sits on the slots' near page. It was at `+0x4e0` until 18 Nov: the area jobs' probe site took that offset the
same day this module was written, the module armed second won, and the first resource probe an NPC dropped called this
stub in place of its job stub: both clients ended with an access violation a tick later. So the stub's bytes must be
untouched (or already this module's) before they are written (`why=stub_taken`). It was at `+0x600` until 19 Nov: the
faction presentation's character lookup stub took that offset the same day. It is at `+0x700` now, and a test checks
that no two near-page stubs share bytes.

## 2026-11-19: a session default
Soak before it became a default: a two-client session left alone (players idle, the NPC universe running) for 108,116
ticks, every digest part and every world census equal, `waited=0 lost=0` on both clients. The wait path ran in
sessions with ten phantom players (`waited=` 8 and 11, `lost=0`, 9,026 ticks in sync), where the run without it parted
at tick 3191 on the runtime IDs from the frame's CreateBody stack.

## 2026-12-02: both X4 builds
The original call bytes and the displacement to the import are computed in the running build.
