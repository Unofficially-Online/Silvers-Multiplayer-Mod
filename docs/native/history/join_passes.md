# Join passes: history

Why a joiner replays the session's passes of the join tick at its admission. The module:
`src/native/engine/session/join/join_passes.h`. Oldest first.

## What the session's first step after the join starts from (4 Nov 2026)

The session's step T+1 starts from what the gate tick after step T joined: the synced passes kicked at the end of
step T (`determinism/physics/mass_traffic.h`: mass traffic and the region manager, seeded with key(T-1), joined with
key(T) seeded for the next). They run with the stand-in cameras of T (`determinism/attention/region_camera.h`), and
the pathing pass reads each leader's `+0xf7b` from the copy taken before it (`determinism/navigation/travel_snapshot.h`).

A joiner admits T+1 straight after its load. Its last loading frame's passes ran with the local camera, unseeded, and
were not joined (they ran into T+1). Its view points latched at T+1 for the first time (with the first latch's
attention refresh, which the session made long before), its stand-ins and sites followed after T+2, and its first
pathing pass read the live `+0xf7b`. In late-join tests the region pass, mass traffic and the travel snapshot parted
at the first step after the join, and a fixture actor parted 17 ticks later.

## The four steps

At the admission (main thread, once the session's T is published, the MoveWorker parked at its frame start: nothing
of a frame runs meanwhile):
1. The loading frame's synced passes are waited out (their ready bytes), and each is seeded for the pass of T with
   key(T-1), as the session's join after T-1 seeded it.
2. The slot ships are resolved as the pilot pass resolves them; the view points are latched (data only: no attention
   refresh, so the latch at T+1 finds them unchanged, as the session's does); the stand-ins are written (a stand-in
   camera is attached to its view point object, so the same objects give the same cameras; no view scenes, field fill
   or shape latch from this thread); and the region camera's pending sites are installed.
3. The travel snapshot is taken and its read moved to the copy (the pathing thread is idle).
4. Traffic and region are kicked as `MoveWorker::Run` kicks them (`0xef4777`, `0xef47d4`: the task's conditions, its
   lock, the ready byte, SetEvent on a parked pass thread), on the pass stride's ticks only, then joined as the gate
   tick after T joins them (the draws counted, key(T) seeded for T+1, the stride's hold for T+1).

A module that is not armed is skipped. A failed step refuses the admission and names the step.

## The view points' poses (4 Dec 2026)

When the pass threads began to read the view points' poses from a copy the MoveWorker makes before its kicks, step 4
took the same copy (`rc_pose_latch`) before kicking.
