# Boot hold: history

What X4 does in the boot frames after a load, and why its first AI update is held. The module:
`src/native/engine/session/boot_hold.h`. Oldest first.

## What boot phase 2 runs (28 Oct 2026, static analysis of X4 9.00 and a census series)

The main thread's loading frames (FrameTick `0xfa2d70`, loading branch) run the loading bank and present; no script
runs on them. The MoveWorker stays in one iteration throughout: module slot 3 (`0xab1100`) calls EnterLoadingMode
`0xac2a50`, GameClass::Load `0x9ee7a0` (MD start-up `0x1120600` with MDScheduler_Update, AIDirector_Import
`0x1069000`, then EventSystem_ProcessDueEvents at `0x9f0a43`: boot event pass 1) and LeaveLoadingMode `0xac2c70`.
That parks on `g_semSimStart` until the next loading frame clears the loading flag and releases it. Then the same
iteration ends with one UniverseFrameUpdate `0x9fdef0`: boot event pass 2 at the frozen load time, MDScheduler_Update,
then the first AIDirector::Move `0x106d250`. That Move resumes every imported context whose blocking action does not
reattach (`0x10666e0`: wake flag `0x80`) and runs them. MainMessageLoop then waits for `g_semSimDone`, so the next
FrameTick sees no loading flag and is admitted as tick 1.

The number of loading frames never changes this work: two boot passes in all 26 clients of the census series, and
the held radar publishes were equal on both clients of every run.

## Why the first Move differed

That one Move runs while ungated threads still work: the radar load pass that GameClass::Load kicks (drained only at
admission) and the pathing pass (joined serially only in gated frames). In one run of the series (12,266 against
12,264 tick-0 entries) the retained tick-0 rows of both clients (the last ~1,900; the ring evicted the rest) were
identical up to the last segment of that Move. Its resumed set and order differed: one owner went idle at tick 0 on
one client and at tick 1 on the other, and fighters resumed in another order on one PC.

## The hold

The call at `0x9fe093` (UniverseFrameUpdate to AIDirector::Move, its only caller) is redirected through a thunk jump
(slot 2032; the rel32 is written inside one aligned qword compare-and-swap at `0x9fe090`). While the gate is active
in boot phase 2 with no admitted tick, the call returns without running Move. Wake requests stay in the current wake
vector (director `+0x200` / `+0x218`; the index `+0x230` is not toggled), and timed wakes and pending resumes stay
queued, exactly as before any Move. Every other call runs Move unchanged, so the first gated frame's Move runs them
after the radar's boot drain and the serial pathing join. Events delivered to contexts before their first Move
already happen natively (boot passes 1 and 2); the hold adds tick 1's pass.

Admission needs at least one held call. Another thread or director in phase 2, or no hold at admission, stops the gate
with reason 86; the stop restores the call. The caller's bytes (`0x9fe074`, 36 bytes) and Move's wake-vector prologue
(150 bytes) are fingerprinted before the patch.

## Default on (1 Nov 2026)

Made by default off; on in every session since the session defaults turned everything on.

## The Linux gate (30 Oct 2026)

The Linux gate (`linux/gate_boot_hold.h`) defines the director and its own patch of Move and shares the rest.
