# View cameras: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/view_cameras.h`
(before the move `lockstep_view_cameras.h`; a part of view points by include, a module of its own). Newest last.

## 2026-11-11: the speaker of a comm call

In a session the comm monitor of a story call ("Incoming call", cutscene key ShowNPCFace) showed a bare hull instead of
the speaker. Natively a cutscene camera is in the universe's camera list (`+0x2c0`, count `+0x3c0`), and the attention
implementations raise what the camera is anchored in: the ancestry test `0x3e50e0` (CutsceneAnchor, level 11: the
interiors and the ship around the anchor), Object `0x6d20b0` (nearby, 9), Zone `0x843b20` (8 / 7). So the speaker's ship
gets its interior and the speaker stands in it. Under view points the stand-in universe has no camera at all (the
cameras are each client's own), and the view triggers refuse the shot's own re-evaluations (the counts cutscene=8/0/8/0
of that session: eight calls, each refused at the shot's first update and at its end). Nobody raised the ship.

What a camera is to those implementations (read from all of them, 9.00): the byte `+0x870` (active), the anchor
`+0x770`, its vtable slot 1 (the cutscene camera's is `mov al,1`), and its position through `0x97a300`, which needs
`+0x778` and, with the mode `+0x868` zero and `+0x20` zero, answers the anchor's own transform. So a stand-in works:
0x940 zero bytes with the cutscene camera's vtable, `+0x770` = `+0x778` = the anchor and `+0x870` = 1.

Which anchors: the camera shots of cutscenes in the manager's list `+0x30` (the simulation's cutscenes: MD starts them
on every client alike; cutscene_ready rests on the same list). A camera shot's update makes its camera at its first
pass and calls SetAttention(target, 1) (trigger site `0x10d831a`, the shot in r14); the shot's end calls it again
(`0x10d5f5b`, the shot in rbx). Both are refused as before, but noted here: the shot, its cutscene
(`[[shot+0x50]+0x70]`, with its ID `+8`) and its target's component ID (`shot+0x20`). The register is read by unwinding
to the site's own frame (the image's unwind data, as the back trace the trigger test already takes). A shot of a
cutscene that is not in that list (a client's own: a menu's preview, in the manager's other list `+0x50`) is counted
and left alone.

At the next latch (every client's same tick) the noted shots become viewers and the ended ones stop: the stand-ins go
into the stand-in universe's camera list and the anchor's chain is recomputed as for a changed view point. A shot whose
cutscene has left the list, or whose ID is another's now, stops at that latch too. The anchor is found again by its ID
before every evaluation while a stand-in is shown (a component that is gone leaves the stand-in inactive). Rendering
and X4's cutscene manager are untouched. Not covered: a player who joins while a call runs (the join package does not
carry the shots; the call's viewers are missing on the joiner until it ends).

Two runs (two clients, a story call for player 2, twice): the speaker in her cockpit on both clients' monitors, the
shot noted and ended at the same ticks on both, no mismatch, world checks and runtime IDs equal. A session default the
same day.

## 2026-11-24: animated shots (native_gate_view_cameras_animated)

A call can film its speaker with a Cutscenes::CameraAnimated shot (vtable `0x2c6d5d0`): its update
CameraAnimated::vfunc2 `0x10e22f0` makes its camera at the first pass and calls SetAttention(target, 1) at `0x10e2afb`
(trigger site `0x10e2b00`), refused by the view triggers as the camera shot's is, and so far not noted: nothing raised
the speaker's ship and the call's video was black (a mission's call: cutscene= went 13/0/13/0 -> 13/0/13/1, the
VIEW_CAMERAS adds stayed 13). Its shot has the camera shot's layout where this module reads it (read from `0x10e22f0`,
pinned up to the site): the shot is the update's rcx, kept in r14 for the whole function (`mov r14,rcx` at `0x10e2361`,
never written again), its target's ID at `+0x20` (`add rcx,0x20` -> `0x1102ae0`, the camera shot's own lookup), its
cutscene `[[shot+0x50]+0x70]` (`0x10e2379`, `0x10e2394`). So the site is noted as `0x10d831a` is, the shot read from r14
by unwinding; its end is the shots' common end (`0x10d5f5b`).

## 2026-11-26: the stand-in anchored where X4's camera is

A stand-in is anchored where X4's own camera is (the shot's camera `+0x18`, its `+0x770`); the target only when that
has no ID or the latch does not find it. A still shot's camera is anchored at its target (ShotCamera::vfunc2
`0x10d7f60`: `0x985f50(camera, target)`); an animated one's at the positional of its animation inside the target (class
`0x4d`, found by the name hash of its ObjectRef), and that positional is what the ancestry test `0x3e50e0` raises from.
The difference showed with the call key ShowPilot (libraries/parameters.xml npcdummy: a speaker without a place of their
own, in the pilot seat of the anchor macro cutscenecore_talknpc_02 in a black zone; the Teladi start's Envoy calls):
anchored at the target, the speaker's seat below it was never raised and the monitor filmed an empty chair, on every
client.

## 2026-12-02: one gate for both X4 builds

The pins are mapped to the hotfix build through the build table like every other pin.
