# Render midstep: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/render_midstep.h`. Newest last.
Background: docs/PIPELINING.md.

## Why

In a busy scene the MoveWorker needs about the whole tick for a step, so X4 showed one frame per step: a render-only
frame (render_frames) needs the MoveWorker free for a whole frame interval between two steps, which never happens.
Here the MoveWorker builds one more picture inside the step, at the one point where nothing else runs, and the main
thread draws and presents it beside the rest of the step.

## X4's frame (9.00, read in the binary)

- Main loop (MainMessageLoop, 0x12ae880): while frameInFlight (0x31c20cc), `WaitForSingleObject(g_semSimDone
  [0x3d79108], 16)` at 0x12ae895 (`ff 15`, through the import slot 0x1bc14b0). A timeout (0x102) pumps window
  messages and waits again; signalled, FrameTick 0xfa2d70 runs at 0x12ae9d2 (the gate's frame hook).
- FrameTick's step path: the time advance (dt > 0); PublishComponentViewCache 0xef41e0 (the main thread's side: under
  the lock 0x3d79118 it waits until the off-MoveWorker readers 0x3d79110 are out and copies the MoveWorker's view-bank
  indices 0x38f4ee0 / 0x2f4b71c into the published ones 0x38f4eb4 / 0x2f4b718; the MoveWorker swaps its own pair in
  slot 3); then `[[0x6cf1578]+0x1e8] = 0`; and, when `[frame+0x1e4]` and not `(0x6adfbc0 & 0x40000)`:
  FlushDynamicMeshUploads 0x1034530, RenderFrameData_Reset 0xf46e20 (on `0x3d7cf10 + idx*0x16a9af0`: the half the main
  thread drew last; idx = 0x6b66280), `idx ^= 1` (the half the MoveWorker's slot 10 just wrote is drawn now; slot 10
  always writes idx ^ 1); ProcessDestroyQueue 0x104cef0 (`[0x6cf2a80]+0x2520`); ProcessGraphicsStateChanges 0xfa3690;
  ReleaseSemaphore(g_semSimStart). Then beside the MoveWorker's frame, with g_MoveWorker [0x38f4ee8] and
  `[frame+0x1e4]`: BeginThreadedRenderFrame 0xfa23a0, RenderPreviousFrame 0xf9ff40(frame, 1) (the lists' draw),
  PresentAndFrameLimit 0xfa2ba0(frame, al, 0) (present and X4's frame limit; `[frame+0x228]` = ms since the last
  present).
- MoveWorker::Run 0xef4400: the wait for g_semSimStart (0xef45ea), the pathing kick (0xef4614: the gate's
  path_release; with serial pathing the pass is joined inside it), SyncThreadGameTime 0x14b8e20, 0x391d150..0x391d19f
  zeroed, the camera pre-pass 0x97a160 for each camera of g_Universe (+0x2c0, count +0x3c0), VBI slots 0..16.

## Where the extra slot 10 runs

Inside path_release, right after the pathing join (and the gate's join work), before SyncThreadGameTime and slot 3.
Not during the pathing pass: the pass's batch jobs read the published view caches (path_transforms: the formation
site's composition, the nav= and spaces cases, the velocity variant, the inline parent walks). That is the same bank
the render's display layers swap pose blocks in (stage 3, own-ship prediction) and the presentation scope writes the
canonical player in.

At the join point no other thread runs gate or simulation code: the pass is joined, mass traffic and region were
joined at the gate tick, and the main thread is parked in the wait below (the module takes it by compare-and-swap
first). That is the environment of a render-only frame between two steps: the MoveWorker reads the view bank that step
N's slot 3 published, its thread game time is still N (SyncThreadGameTime comes after), and the render-only frame's
guards all apply (render RNG split, local runtime IDs, presentation scope, anim-listener holds, display offset,
own-ship prediction: rf_frame_open is set for the call, and the display offset is the midstep's own). Two differences,
both handled: the global game time already holds N+1 (FrameTick N+1 advanced it; display only), and the gate's tick
counter is N+1, so stats.issued reads N for the length of the call (the step's samples are N's; only the MoveWorker
runs gate code then).

## The handshake

X4's own frame handshake, without the step boundary:
- MoveWorker: state PARKED -> RENDER (by compare-and-swap; else skipped, `main_busy`); 0x391d150.. zeroed and the
  camera pre-pass as its frame does; VBI slot 10 through its vtable (the render RNG wrapper); state READY and our
  event. It waits until the main thread has taken the lists (FLIPPED, at most 2 s, else stop 241) and goes on.
- Main thread: its wait (0x12ae895 re-pointed: `ff 15` into a pointer slot on a private page) waits on {g_semSimDone,
  ready}. On ready: `[[0x6cf1578]+0x1e8] = 0`, 0x1034530, 0xf46e20 on the drawn half, `idx ^= 1`, 0x104cef0
  (FrameTick's part, with the MoveWorker parked), FLIPPED. Then at the due time (one frame interval after the step's
  FrameTick started) 0xfa23a0, 0xf9ff40(frame, 1), 0xfa2ba0(frame, al, 0) and X4's frame count `[frame+0x238] + 1`,
  and back to the main loop with WAIT_TIMEOUT: frameInFlight stays 1, and the next FrameTick comes with g_semSimDone
  as before. If g_semSimDone is signalled while a draw is due, it is drawn first, then returned.
The step's own slot 10 writes the other half as ever (the flip happened before the MoveWorker went on).

The displacement of the `ff 15` call is changed by one 16-byte compare-and-swap of the aligned block that holds it.

## Skips (counted)

A synced traffic or region pass still running (pass_live in RENDER_FRAMES; its place rules it out, the check is
rf_pass_running); render-only frames not ready (rf_ready); a joiner catching up; the main thread not parked; a midstep
this step already; Streamline's Reflex sleep / DLSS-G paths (bytes 0, 4 and 3 of `[[0x6cf1908]+0x30]`) or frame
generation (`[0x6cf2bc8]+0x25e71a`); X4's background CPU throttle (0x2f4b9d2, and not 0x38f52ed or 0x38f52ee); no
rendering or a graphics change pending (`[frame+0x1e4]`, `0x6adfbc0 & 0x40000`, g_MoveWorker); and a frame that would
present less than half a frame interval before the next step is due (`late=`).

Streamline merely on gets a new frame token for the midstep's frame, as FrameTick's start does (0xfa2d9b..0xfa2de9:
slGetNewFrameToken 0x6b662e0 (state+0x38, NULL); an error is only counted, as FrameTick only logs it; the token's
first virtual as X4 calls it; and the byte +0x1060 that has RenderView tag this frame's resources).

## Adaptive (release line 22)

The midstep frame is drawn unless the game is clearly behind. The main thread notes at each step's start the last
step's period (FrameTick start to FrameTick start) in a window of the last second (gate_tick_hz periods; a stall of two
ticks or more is no period), and that step's own busy time: the period less the pace hold and the relay permit wait
before the new FrameTick (both idle) and less its own midstep's MoveWorker cost. At the join the MoveWorker skips the
midstep only while the window's step rate is more than 5% under the tick rate (below 28.5 steps a second at 30 Hz:
`behind=`), or when the last step's busy time alone was over 125% of the tick (41.7 ms at 30 Hz: a stall step,
`budget=`). A step a little over the tick is no stall: on one test save 21% of the steps were (about 31 ms on average,
often a little over 33.3), and skipping them cost one client a quarter of its midstep frames. The row keeps the
estimates: the busy time (last, and a moving mean of a quarter), the window's rate, and predict_us = busy + the
midstep's measured cost + 1 ms (the room it would need; information only). No data: drawn.

Display offset s: (due - the step's FrameTick start) / T, clamped to 0..1: about 0.5 at 60 fps and 30 Hz.
Cost: slot 10 (render preparation) and the flip are on the MoveWorker's path (mw_us); the draw and the present are not.

Frame times: the main thread notes the end of every present (step frames, render-only frames, midstep frames),
whether or not the key is on (gate.render_present_status: present-to-present intervals p50/p90/p99/max, frames per
step).

Fail closed: pins of every site it relies on (checked at the install, on the main thread, before the first one); the
site checked every gate tick; a flip that does not come stops the gate (241); finish() restores the site by
compare-and-swap (the pointer page stays mapped: a wait in progress returns through it).

## 4 Dec: deferred draws

Before 4 Dec, when the step ended before its midstep picture was due, the main thread slept until the due time, up to
60 ms, with the step's report unsent and the gate's work for the step not begun (`early_done`: 22 to 35% of the
midsteps in a far-apart battle). Now the picture stays flipped and is drawn at its due time by the gate's waits on the
main thread (rmid_draw_due: the pass join, the permit wait), at the latest before the next FrameTick.

## 4 Dec: pacing ('even', 'frames', 'front')

With render_frames' pacing 'even', while the session is behind, the midstep is still drawn on a PC that is not the one
holding it back: its own work for a step (the larger of the last step's and the moving mean, without the pace hold, the
permit wait and the midstep), the midstep's cost (none measured: 3 ms) and the 1 ms margin together within 85% of the
session's step period. Such a PC waits for the others' inputs that long each step, so the midstep's MoveWorker time
comes out of its wait and its report still leaves before the slow PC's: the session's rate is the slow PC's as before
(`slack`, counted). The PC that holds the session back keeps its rule: behind. 'frames': drawn while behind whatever
the cost (a measurement), stall steps apart.

'front' (an option, not the gate's pacing): 'even' plus a rule for the window in front. Found in a hand test of 'even'
(two clients on one PC, 14 to 29 steps a second): the window in front was the slightly slower client and drew one
picture per step, 14 to 22 a second, while the window nobody looked at had the slack and drew two. With 'front' the
window in front draws the midstep on the PC that holds the session back too, while its cost stays within 8% of the
session's step period (`front`, counted); a window that is not in front does not pay for a picture nobody sees. It is
not the gate's pacing because the midstep's slot 10 runs on the MoveWorker inside the step, so on the PC that sets the
session's rate every such picture is step time: in a far-apart battle (2 clients, 150 ms) 14.25 -> 13.32 steps a
second (-6.5%) for 21 and 15 -> 26.6 and 26.3 pictures a second. The step rate comes first.

The anchor under 'even': when this step's own work is expected to end early enough for a render-only frame before the
next step is due, the next FrameTick is that frame, at the end of the step's work, and the hole to fill is the step's
work alone: its middle. The picture this frame continues was first shown by the previous gap's first render-only frame
when there was one (rf_gap_first), else by this step's FrameTick. One anchor for every extra frame of a step: the drawn
time never runs back between a gap's last frame and the midstep (it did with both kinds in one step: the midstep
counted from the FrameTick, up to a whole gap later than the gap's frames).

## 4 Dec: the pass stride's phases

With native_gate_pass_stride 2 the traffic and region passes run every second tick, and their join can be most of that
step's period (about 100 ms with the passes, 40 without, in a far-apart battle). The mean period (70) put a short
step's midstep 5 ms before the next picture and a long step's at a third of its hole, and spread one step's motion over
a time neither step has. So the period and the display unit are kept per phase of the stride (the steps counted from
the first: one step a tick); the step that begins takes its own phase's, and the render-only frames of the gap after
it take the next phase's (rmid_unit_gap). One phase (no stride): as before.
