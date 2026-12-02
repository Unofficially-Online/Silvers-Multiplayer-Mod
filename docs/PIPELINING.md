# Pipelined presentation: a frame drawn while the step simulates

Status: built, `native_gate_render_midstep`, a session default since 27 Nov after its mixed-session proofs (below). See
"As built"; the plan that follows it was checked in the binary and corrected there. Addresses are X4.exe 9.00 RVAs, read in the binary (`x4-re/bin/X4.exe`).
Measurements are from the rk9 save continued solo and in two-client runs on the main PC (perf2 session, 26 Nov).

## Why

In a busy scene a step takes about 33 ms of MoveWorker time, so X4 shows one frame per step: 27 fps on rk18,
30-31 fps on the perf2 candidate (render-only frames in 4-7% of steps), 33-40 fps with two clients.
Render-only frames (`lockstep_render_frames.h`, `native_gate_render_fps`, on by default) only fit between two steps,
when the MoveWorker is idle for a whole frame interval, and in a busy scene it never is.

Inside each step the MoveWorker already waits idle: the pathing join (`path_release`, hook site 0xef461a) waits about
10.4 ms for the pathing pass (head 1.0 ms, span 9.1 ms, tail 0.3 ms; TRAVEL_DETERMINISM `join_wait_us`). Slot 10 alone
(GameRender::Move) takes 1.15 ms median per call (mean 1.3, p90 1.9; FRAME_TIMING `slot10_us`); a render-only frame
costs the MoveWorker about 1.8 ms (`rframe_us`). One extra frame per step fits in that wait: about 60 fps shown at a
30 Hz tick in the busy scene.

## What blocks a frame during a step today

Main loop (0x12ae7d0), the part that matters:

| RVA | what |
| --- | --- |
| 0x12ae880 | `while frameInFlight` (byte 0x31c20cc) |
| 0x12ae895 | `WaitForSingleObject(g_semSimDone = [0x3d79108], 16)` (import slot 0x1bc14b0) |
| 0x12ae8a8.. | on WAIT_TIMEOUT (0x102) and flag word 0x6adf9fc bit 2 clear: `PeekMessageW` / Translate / Dispatch, loop |
| 0x12ae8f5 | signalled: `frameInFlight = 0` |
| 0x12ae91a..0x12ae9b3 | input state copy under the lock at [0x6cf1560]+0x8e28 (key bits 0..0xef) |
| 0x12ae9d2 | `FrameTick([0x6cf1578], sil)` (0xfa2d70; the gate's FrameTick hook sits on this call) |
| 0x12ae9d7 | `frameInFlight = 1` |

So the main thread draws only inside FrameTick, and FrameTick runs only once the step has signalled g_semSimDone.
During the step the main thread only pumps window messages every 16 ms.

## FrameTick's step path, in order (0xfa2d70)

1. Time advance only when dt > 0 (0xfa330f comisd/jbe; dt is the word 0x6adfc60 with the gate's dt patch), game,
   real and unpaused time under the lock 0x6b60e10.
2. 0xfa3384: byte 0x31c2070 = 0; **0xef41e0: the view-bank handshake with the MoveWorker** (writes 0x38f4ee0, the
   MoveWorker's read bank; EnterCriticalSection / ResetEvent / WaitForSingleObject on the objects at 0x3d79110,
   0x3d79118, 0x3d79140). Never call this in a presentation-only frame.
3. While the MoveWorker is still parked (before its release):
   - `[[0x6cf1578]+0x1e8] = r12d`;
   - if `rdi+0x1e4` and not (0x6adfbc0 & 0x40000): 0x1034530, then 0xf46e20 on the render-list buffer
     `0x3d7cf10 + idx*0x16a9af0` (idx = dword 0x6b66280), then `idx ^= 1` (0xfa33d5);
   - 0x104cef0 (`[[0x6cf2a80]+0x2520]`).
4. 0xfa33f2: 0xfa3690 (a second, full render path; when it returns true FrameTick releases the MoveWorker and is done).
5. Otherwise: `[0x6cf1888]+0x3b8` vfunc +0x18 (when set), **ReleaseSemaphore(g_semSimStart = [0x3d79150], 1)**: the
   MoveWorker starts the next step.
6. Concurrent with that step, when `[0x38f4ee8]` and `rdi+0x1e4`: 0xfa23a0 (vkUpdateDescriptorSets), 0xf9ff40 (rcx=rdi,
   dl=1: the lists' draw, vkCmdEndRenderPass), 0xfa2ba0 (rcx=rdi, dl=al, r8=0: present and X4's frame limit, QPC/Sleep,
   0x6adfbb0/0x6adfbb4); else 0x104d460 + 0xfa4030.

Part 6 is built to run beside a step; part 3 runs while the MoveWorker is parked.

## The MoveWorker frame (MoveWorker::Run 0xef4400)

The Gravidar publish (moved into the pathing kick by the gravidar module), the wait for g_semSimStart (0xef45ea), the
pathing kick (`path_release`, 0xef461a), the thread's game time, the camera view-block reset, VBI slots 0..16 from
g_VbiTable (a NULL entry is skipped, 0xef469b; slot 3 universe update / BuildCache / bank swap, 6 UI and probe,
8 animation, 10 GameRender::Move), the sound accumulator, g_semSimDone, then the mass traffic (0xef4777) and region
(0xef47d4) kicks. `path_release` runs before slot 3, so the view banks are still the ones the last FrameTick published.

## What slot 10 reads (from `lockstep_render_display.h`)

- View caches of the read bank: `object+0xe0+A*0x80`, A = `*0x38f4ee0` (the MoveWorker's read bank): cached parent
  +0x00, children +0x10/+0x18 (each entry holds a reference), pose block +0x28 (0x70 bytes). The render walk 0x3de630
  composes model-views from the pose blocks and **falls back to the component's own transform when the pointer is
  NULL** (a live read of simulation state).
- The camera view bank: `camera+0x30+A*0x2b0` (camera = `*(g_Universe 0x3d198f8)+0x3d0`), refilled by slot 3 (0x9799f0)
  into the write index and made the read index by the swap; reader 0x979ef0; the eye 0x9835a0, stored at camera+0x890.
- Between two FrameTicks the read bank does not change, so a slot 10 run inside `path_release` draws the state the last
  step published, as a render-only frame between steps does today.

## As built (27 Nov, `lockstep_render_midstep.h`, stop reason 241)

Checked in the binary first; two corrections to the plan below.

1. **0xef41e0 on the main thread does not write the MoveWorker's read bank.** It copies the MoveWorker's pair
   (0x38f4ee0 read, 0x2f4b71c write) into the published pair (0x38f4eb4 `g_ComponentViewCacheIndex`, 0x2f4b718) that
   threads with TLS+0x314 == 0 read, after the off-MoveWorker readers (0x3d79110) are out. The MoveWorker swaps its own
   pair in slot 3 (0xef41e0's MoveWorker branch, from UniverseFrameUpdate). So step N's own slot 10 draws the bank step
   N's slot 3 wrote, and from FrameTick N+1 on the published bank is that same bank P.
2. **Slot 10 must not run beside the pathing pass.** The pass's batch jobs read the published view caches, bank P
   (`lockstep_path_transforms.h`: the formation site's composition in the not_ancestor case, the nav= and spaces
   cases, the velocity variant 0x3df3f0, the inline parent walks). Our display layers swap pose-block pointers in
   exactly those caches inside slot 10: stage 3 (`lockstep_render_display.h`), the own ship's predicted pose
   (`lockstep_own_predict.h`), the walking figures (`lockstep_render_foot.h` on contrib/ferrite-walk-smooth). The
   presentation scope writes the canonical player's live parent and control fields and its room's attention. A wingman
   in formation on the own ship would steer toward its leader's drawn pose on the client that draws it. Stock X4 never
   runs the render beside the pass either (its late join comes before slot 10).

So the extra slot 10 runs **inside `path_release`, right after the pathing join** (after the gate's join work), before
SyncThreadGameTime and slot 3. No other thread runs gate or simulation code there: the pass is joined, mass traffic
and region were joined at the gate tick, and the main thread is parked in the hooked wait (taken by compare-and-swap
first, else the frame is skipped). This is the environment of a render-only frame between two steps:
- the MoveWorker reads bank P;
- its thread game time is still N (SyncThreadGameTime comes after);
- the render-only frame's guards apply: `rf_frame_open` is set for the call, so the render RNG split, local runtime
  IDs, the presentation scope, the anim-listener holds, rdisp (with the midstep's own offset), own-ship prediction,
  shots, radar and the walking figures all treat it as one.

Two differences remain. The global game time already reads N+1 (FrameTick N+1 advanced it); that only changes the
picture. The gate's tick counter reads N+1 too, so the call runs with `stats.issued = N`: every display module's
samples are step N's, and only the MoveWorker runs gate code at that moment.

The handshake:
- **MoveWorker** (`rmid_after_join`, once per step): state PARKED to RENDER by CAS. It zeroes 0x391d150..0x391d19f
  and runs the camera pre-pass 0x97a160 for each camera, as its own frame does, then VBI slot 10 through its vtable
  entry (the render RNG wrapper). Then state READY and an event. It parks until the main thread has taken the lists
  (FLIPPED, at most 2 s, else stop 241) and goes on with the step. The step's own slot 10 writes the other half, as
  ever.
- **Main thread** (the main loop's 16 ms wait 0x12ae895, an `ff 15` call re-pointed into a pointer slot on a private
  page, as the mass traffic module does at 0xef45ea): waits on {g_semSimDone, lists ready}. Lists ready:
  `[[0x6cf1578]+0x1e8] = 0`, FlushDynamicMeshUploads, RenderFrameData_Reset on the drawn half, `idx ^= 1`,
  ProcessDestroyQueue (FrameTick's part 3, with the MoveWorker parked), FLIPPED. At the due time it runs part 6:
  0xfa23a0, 0xf9ff40(frame, 1), 0xfa2ba0(frame, al, 0), and X4's frame count +1. The due time is one frame interval
  after the step's FrameTick started, so presents are about T/2 apart. Then WAIT_TIMEOUT back to the main loop:
  frameInFlight stays 1, and the next FrameTick comes with g_semSimDone as before. If g_semSimDone comes first, the
  frame is drawn first.
- Display offset: s = (due - the step's FrameTick start) / T, about 0.5 (rdisp's 'gap' and 'steady' clocks).
- Streamline: on the test PC X4 has Streamline on (byte 0 of `[[0x6cf1908]+0x30]`), so FrameTick's start takes a new
  frame token each frame (slGetNewFrameToken through 0x6b662e0 into state+0x38, the token's first virtual, byte +0x1060
  set: RenderView tags that frame's resources and clears it). The midstep's draw does the same first.
- Skipped and counted: render-only frames not ready, a joiner catching up, the main thread not parked, Streamline's
  Reflex sleep / DLSS-G paths (state bytes 0, 4 and 3: FrameTick's own test), AMD frame generation, X4's background throttle, rendering off or a graphics change pending, and a frame
  that would present less than half an interval before the next step's picture.
- Cost: slot 10 and the flip are on the MoveWorker's path (`mw_us`). The draw and the present are not.
- Adaptive (28 Nov, for rk22, tuned the same day): the midstep frame is drawn unless the game is clearly behind. At each
  step's start the main thread notes the last step's period in a window of the last second (`gate_tick_hz` periods;
  a stall of two ticks or more is no period) and that step's own busy time (the period less the pace hold, the relay
  permit wait and its own midstep's cost). The midstep is skipped only while the window's step rate is more than 5% under
  the tick rate (below 28.5 steps per second at 30 Hz: `behind_skips=`) or when the last step's busy time alone was over
  1.25 x the tick (41.7 ms at 30 Hz: a stall step, `budget_skips=`; first over the tick itself, which on the rk9 save
  skipped 21% of client 2's steps). RENDER_MIDSTEP keeps the estimates: `busy_us=`, `busy_mean_us=`,
  `rate_x100=` (the window's step rate), `window_n=`, and `predict_us=` (busy + the midstep's cost + 1 ms, the room it
  would need; information only). The first rule (skip unless busy + cost + 1 ms fits the tick and the period is within
  2%, DLL 246c9cae) gave back 1.7% of game speed for 20 to 40% longer gaps between shown frames on the rk9 save.
  Measured, the tuned rule (DLL c3c15e66, 28 Nov 06:01-06:38, one turn, two clients; `perf --rule rk22` against rk21
  c0ae574c and rk20 7a973194): on the rk9 save 29.7 ticks/s (rk21 29.3, rk20 29.7), processor time per tick 41.1 ms
  (rk21 42.5, rk20 40.9), frames drawn per tick 2.05 / 1.78 (rk21 2.15 / 2.00, rk20 1.41 / 1.23), the time between shown
  frames 16.5 / 19.0 ms (rk21 15.9 / 17.1): against rk20 every speed measure within 0.6%; against rk21 client 1 +3.6%,
  client 2 +11.2% (its midstep 0.76 per tick: the steps over the tick, 21%, skipped as stall steps; as behind 2.5%). The
  battle at Mars (the battle session of the callvideo branch, tick 1,900 to 5,400, against rk21): 24.3 ticks/s against
  22.8, processor time per tick 52.2 against 57.7 ms; the midstep skipped as behind in 96% of the steps; frames drawn per
  tick 1.03 / 1.57 against 2.00 / 2.53 (client 2, the one waiting for client 1, keeps its render-only frames).
  Measured, the stall step at 1.25 x the tick (DLL dbd4c27a, 28 Nov 09:12-09:54, one turn, two clients, `perf --rule
  rk22` against rk21 c0ae574c and rk20 7a973194): on the rk9 save PASS: 29.5 ticks/s (rk21 29.0, rk20 29.5), per tick
  32.0 / 32.7 ms (rk20 32.1 / 32.9), processor time per tick 42.3 ms (rk20 40.5: +4.5%), frames drawn per tick 2.01 / 1.91
  (rk21 2.09 / 2.00, rk20 1.39 / 1.15), the time between shown frames 16.9 / 17.8 ms (rk21 16.5 / 17.3: +2.1% / +3.1%);
  the midstep in 91% / 90% of the steps, skipped as behind 9% (mostly the first minute after the load) and as stall steps
  0.3%. The battle at Mars (tick 1,900 to 5,400): 23.4 ticks/s (rk21 22.5, rk20 22.7), per tick 40.8 / 40.5 ms (rk20
  43.3 / 42.2), processor time per tick 52.5 ms (rk21 59.4, rk20 53.2), frames drawn per tick 1.12 / 1.53 (rk21 2.00 / 2.52,
  rk20 1.04 / 1.35): the midstep skipped as behind in 96.6% of the steps; against rk20 every speed measure passes, against
  rk21 the shown frames are fewer (the skip, by design).
  Measured on rk21 (always on) on the rk9 save with the perf flight plan,
  two clients: +2.3 to 2.5 ms per tick, -3.7% ticks per second and +10.6% processor time per tick against the same
  build without it, for about one more frame per tick.
  Measured, the first rule (DLL 246c9cae, 28 Nov, `release_check.py perf` against rk21 c0ae574c and rk20 7a973194, the same
  turn, two clients on the rk9 save): 29.8 ticks/s (rk21 29.3, rk20 29.7); per tick 31.5 / 32.1 ms (rk21 32.0 / 32.7,
  rk20 31.5 / 32.1); processor time per tick 40.5 ms (rk21 42.5, rk20 40.3); frames drawn per tick 1.71 / 1.43 (rk21
  2.10 / 2.05, rk20 1.42 / 1.24): about 0.44 / 0.29 midstep frames per tick, the steps skipped for room 0.42 / 0.57 and
  as behind 0.13 / 0.14. Solo (one X4, the same save): 29.4 ticks/s against rk21's 28.9, 1.12 frames per tick (rk21
  2.00; rk20 solo draws none besides the step's own on this save), 439 midstep frames in 4,938 steps.
- Frame times for the A/B: every present (step, render-only, midstep) is noted on the main thread whether or not the key
  is on (RENDER_PRESENT: present-to-present p50/p90/p99/max per status window, frames per step, step period);
  RENDER_MIDSTEP has the counts and costs. `release_check.py perf --with render_midstep` runs the candidate with the
  key as an extra variant.

## Measured (27 Nov, DLL 5ed1f1a5, `release_check.py perf --with render_midstep --repeat 2`)

Setup: the rk9 save continued solo (client 1, x4-d), the perf plan, 6 minutes, ticks 300..10841. Runs were interleaved
off/on and the PC was shared with other agents' X4 runs, so the second off run had a lighter step (sim_us 28.7 ms
against 32.3 ms) and room for render-only frames in 45% of its gaps.

| | off r1 | off r2 | on r1 | on r2 |
| --- | --- | --- | --- | --- |
| frames shown per step | 1.05 | 1.45 | 2.00 | 1.99 |
| present-to-present p50 / p90 / p99 (ms) | 34.5 / 40.0 / 46.5 | 28.5 / 34.8 / 42.0 | 18.0 / 21.0 / 32.3 | 17.8 / 21.0 / 38.5 |
| mean interval (fps) | 33.8 (29.6) | 23.5 (42.5) | 17.6 (56.7) | 17.6 (56.7) |
| worst status window's max interval (ms) | 218 | 251 | 241 | 211 |
| step period mean (ms) | 35.5 | 34.1 | 35.3 | 35.2 |
| MoveWorker frame `sim_us` mean (ms) | 32.3 | 28.7 | 32.2 | 32.1 |

- Midstep frames were shown in 98% of the steps (10,638 and 10,591 of 10,818). The rest were skipped: 146 and 193 as
  too late, 34 because the main thread was still drawing.
- Cost on the MoveWorker per step: 1.25 ms mean (slot 10 1.18 ms, the park for the flip 0.07 ms, max 3.2 ms). The
  main thread's flip takes 0.05 ms and its draw+present 1.23 ms, both beside the step.
- The release check's merged verdict: per tick +1.73 ms (sim+pre, inflated by the lighter off r2), 29.1 to 28.7 ticks
  per second (-1.4%).
- Display offset: s = 0.56 mean. RENDER_DISPLAY confirms the motion: with it off, 10,431 frames advance the drawn time
  by a whole step; with it on, 182.
- Window capture (ffmpeg gfxcapture of the client window only, every window update with its own timestamp, 20 s at
  150 s and 205 s into a run): off 26.3 and 47.3 updates/s, on 52.9 and 55.9 updates/s (p50 17 ms). X4's own fps
  counter reads 29 off and 49 on.
- The captured phase is straight flight toward a planet, so frame differences there are small either way. A visual check
  with moving ships belongs to the battle take of the mixed proofs.

## Proofs (27 Nov, merged tree 2793117e, DLL 42d77083)

Two clients on this PC (x4-a + x4-b), the same DLL, the relay comparing every tick's digest with the world census every
300 ticks folded in. Each client's census hashes were also compared afterwards.

| session | key on | ticks | relay mismatches | census captures equal |
| --- | --- | --- | --- | --- |
| Terran battle at Mars (showcase session-terran, plan 'terran') | client 2 only | 5,800 | 0 | 20 of 20 (1..5,700) |
| rk9 save continued, the perf plan | client 2 only | 21,640 | 0 | 73 of 73 (1..21,600) |
| Terran battle at Mars | both clients | 5,800 | 0 | 20 of 20 |

Frames, the same sessions, so the same steps on both clients. Present p50 and p99 are the medians of the status
windows (60 ticks each); fps is from the mean interval:

| | key off | key on |
| --- | --- | --- |
| battle, ticks 2000+: frames per step, present p50 / p99 (ms), fps | 1.16, 42.0 / 89.4, 23.5 | 2.02, 21.5 / 30.6, 41.4 |
| rk9 mixed, ticks 300+: frames per step, present p50 / p99 (ms), fps | 1.64, 26.0 / 36.9, 45.2 | 2.00, 17.3 / 21.8, 55.9 |

The step period is the same on both clients because lockstep holds them together: 45.6 ms in the battle, 36.0 ms on
rk9. The key-off client's lighter steps leave room for render-only frames, which is why it shows 1.64 frames per step on
rk9.

MoveWorker cost of the midstep frame: 1.37 ms on rk9 and 2.1 to 2.4 ms in the battle (slot 10 draws more there).

A solo battle run with the key on, captured from tick 2050 (ffmpeg gfxcapture of the X4 window only, every window update
with its timestamp):
- 41 updates per second, and 827 of 828 updates changed the picture.
- The frame-to-frame differences are even (alternate-frame means 1.10 and 1.19). Every midstep frame shows the ships in
  between, not a repeat of the step's picture.
- No tearing (windowed, DWM-composited).
- The HUD's speed readout changes at step frames, and its brackets hold the step's projection in midstep frames, as in
  render-only frames.

Still owed: the release check's satellite with 2 and 3 clients and the key on (a later turn of the pair slots).

## Plan (26 Nov, superseded where "As built" says so)

Suggested key: `native_gate_render_midstep` (needs `native_gate_render_fps` and its requirements).

MoveWorker side, in `path_release` while it waits for the pathing pass:
1. When a frame is due (the render-only frames' planner `rf_plan`, `lockstep_render_frames.h`, with the step's start as
   the last frame), run g_VbiTable[10] through `render_rng_execute` (`lockstep_render_rng.h`: render RNG split,
   presentation scope `pres_render_call`, own-predict, `rdisp_*` display offset, local runtime IDs
   `native_gate_runtime_ids_local`, the effect-ID handling of render-only frames). Display offset: the existing 'gap'
   clock gives about 0.5 step for a frame half way through.
2. Signal the main thread ("lists ready") and park until it has taken the buffer (its part 3 below is done).
3. Go on with the join and the step. The step's own slot 10 must not start before the main thread has flipped the
   buffer (hold at slot 10's entry, the gate already wraps it).

Main thread side, hooked on the 16 ms wait at 0x12ae895 (an import-slot call: replace with a gate wait on
{g_semSimDone, lists-ready}):
1. Lists ready: run FrameTick's part 3 (0x1034530, 0xf46e20 on the current buffer, `idx ^= 1`, 0x104cef0) with the
   exact arguments FrameTick passes; no time advance, no 0xef41e0, no g_semSimStart.
2. Release the parked MoveWorker by the gate's own event.
3. Part 6 (0xfa23a0, 0xf9ff40, 0xfa2ba0), as FrameTick does beside a step.
4. Back to waiting; g_semSimDone and the next FrameTick as before. frameInFlight stays 1 throughout.

This is X4's own frame handshake (MoveWorker parked while the main thread takes the lists, draw beside the step), only
without the step boundary.

## Risks (determinism first)

- **Slot 10 beside the pathing pass.** Today's render-only frames run slot 10 with nothing else running. Here the
  pathing pass runs on the pathing thread at the same time. Slot 10 must not write anything the pass reads. Known
  writes: the render walk's transform fallback (GetTransformImpl refreshes cached transforms), effect spawns, and
  **the 0x100000 flag at 0x75049a that BuildCache (slot 3) reads**: the same path caused the bay-mesh desync before
  (Component::BuildCache serving listeners on the looking client; fixed by the cache-build hold, integration 2af6fe74).
  Audit every write slot 10 makes while the pass runs; hold or redirect what the pass could read.
- Render-list pairing: two flips per step must keep the MoveWorker/main-thread buffer ownership consistent with
  frameInFlight; the step's slot 10 must never write the buffer the main thread is drawing.
- X4's frame limit in 0xfa2ba0 sleeps on the main thread; with two presents per step it must not delay the next
  FrameTick past the step's pace deadline.
- Unchanged limits of render-only frames: slot 4 (input) and slot 6 (HUD, UI) do not run in the extra frame; input waits
  for the next step's slot 4, the HUD stays at the step's projection (own-predict's HUD offset applies).
- Fail closed like the other render keys (a new stop reason): any entry, pointer or buffer index not as left.

## Proofs

1. Mixed sessions with the key on for one client only (the other client unchanged): census and per-tick digests must
   stay equal for the whole run (display only). Run on the busy rk9 save and on a station/dock scene.
2. Release check satellite, 2 and 3 clients, with the key on everywhere.
3. Frame pacing on the busy save: frames per step, frame intervals, the longest frame (FRAME_TIMING `rframes`,
   `rframe_us`, `slot10_us`; release check perf `frame_us`), against the same build with the key off; the step time
   (sim+pre) must not grow by more than slot 10's cost.
4. An A/B of the pathing wait with the key on (`join_wait_us`, `span_us`): slot 10 must not slow the pathing pass.

## The UI between the steps (1 Dec, after the user's 0.24 test; the boxes built, the UI pass planned)

What the user saw at about 60 fps with the midstep frame: the HUD's square boxes, the map's icons and camera, and the
map's drag and zoom moved at the step rate (about 29 Hz, uneven when steps are busy). The extra frames run slot 10 only
("Unchanged limits" above): slot 4 (input) and slot 6 (UI::CUIController::Move, every Lua onUpdate) run once a step.

Built: `lockstep_hud_boxes.h` (native_gate_hud_boxes, a default). In every slot 10 call the target system's boxes go to
that frame's projections (its own script's placement, re-run for the positions only, in its own Lua; HUD_BOXES status).
It covers the flight HUD's boxes and icons, not the menus or the map.

Plan for the map and the fullscreen menus (not built):
- While a fullscreen menu or the map is open (the menu state the gate already reads), run slot 6 in the extra frames
  too, through the same entry the step uses (pres_ui_move with the presentation scope on clients 2..N, ophud's swaps),
  after the frame's view state is in place and before slot 10. The UI's real-time clocks (getElapsedTime) already run
  on wall time, so animations need nothing more.
- Input: run the part of slot 4 that serves the UI (the mouse and keys of the menu contexts: map pan, drag, zoom,
  scroll, clicks), not the flight contexts. Every input that reaches the simulation already goes through the stock
  capture (lockstep_pilot_stock.h) or the UI replay (ui_replay: captured calls applied at their tick on every client),
  both of which fill the record being built for the next step; an action captured in an extra frame lands in that
  record, as one captured in the step's own frame does.
- What must hold (the census decides): the UI guard (native_gate_ui_guard) refuses or captures every UI call that writes
  shared state, in an extra frame as in a step's; ui_lazy, ui_holds and the runtime IDs of UI elements count per tick,
  not per call, and need reading for a second UI pass per tick; a menu's onUpdate that polls the simulation (the map's
  object lists) reads the step's state twice, which is what X4 does at a higher frame rate anyway.
- Proofs: two clients at 150 ms with the map open on one, dragged and zoomed for 10 minutes, census and digests equal,
  UI_GUARD and UI_REPLAY counters against a run without it; the map's camera and icon motion per frame (from window
  captures) against vanilla.
