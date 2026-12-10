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

The g_semSimDone release (0xef4771, `mt_pose_release` in `lockstep_mass_traffic.h`, 4 Dec) first copies every latched
view point's pose in each frame of its chain (`rc_pose_latch` in `lockstep_region_camera.h`), while no pass runs. The
traffic and region threads read that copy and never ask a view point's controller: U::PlayerController's pose at a time
(0xd8a680) writes its time-keyed map on every ask without a lock (the user's crash at 0xe7bc20 on the traffic thread)
and blends with the asking thread's clock. REGION_PASS's `pose=` counts latches, skips (a pass running), answers from
the copy, composed answers, X4 answers that reached a view point, asks at another time and stale chains.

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
  frame is drawn first. Each entry also gives back the mass traffic and region ready bytes the pass stride holds
  (lockstep_mass_traffic.h) once X4's world teardown 0x9ec1d0 has set appStateFlags & 8: the teardown runs in a
  MoveWorker slot and waits without a limit for each task's pass when its ready byte is 0, and the gate tick that
  gives a held byte back waits for that frame (3 Dec: Exit to main menu at stride 2 hung X4 for good). The byte comes
  back as the task's own park gives it, with the done event set for a waiting teardown (`teardown_gives=` in the
  MASS_TRAFFIC row).
- The quit (4 Dec: both X4 windows of a live game closed while one waited for a dropped peer; that X4 stayed alive
  without a window). Closing the window, Alt+F4 or Quit ends X4's main loop at its WM_QUIT (0x12ae9de), a frame in
  flight or not; the shutdown 0x1226980 clears the MoveWorker's running byte, releases g_semSimStart and waits for
  the MoveWorker's thread without a limit (0x1226a0a). The MoveWorker's exit path (0xef4897) sets appStateFlags & 8 and
  tears the world down (0xef4940 -> 0x8d2b80 -> 0x9ec1d0), so a held pass is the same hang, but the main loop's frame
  wait that gives it back never runs again. That wait goes through the mass traffic page as well (the call's bytes from
  0x12269f4 checked; any other code leaves it X4's): 16 ms waits with the same give between them, an `EXIT_NOTE
  what=pass_given` line in the crash note for each give (`quit_site=`, `quit_waits=`, `quit_gives=` in the row).
  The gate's own waits (the relay, a stall) see the close the player asked for while the gate holds the main thread
  (closed_window: WM_QUIT, WM_CLOSE, WM_SYSCOMMAND SC_CLOSE, the close button's click, Alt+F4) and stop with reason 6.
- Quit and Exit to main menu (lockstep_leave.h; 7 Dec: player 2's X4 crashed after Quit): X4 marks its running module
  ended (the game client [0x6cf1520]+0x2a0, the module's +0x70 = 2 or 3), and the next frame's GameClient::Move tears
  the world down; the frames after it still come through the gate. The gate's frame hook asks for that mark first
  (and, as a fallback, whether the world went already) and stops with reason 6 before anything of it touches the
  world; `EXIT_NOTE what=left` in the crash note. The crash was this client's own music (lockstep_local_audio.h, players
  2..N only) read from its freed player. Every stop of a playing gate tells the relay (NGLEAVE), which drops the slot
  once the others wait for it.
- The world's teardown with players 2..N (lockstep_player_gone.h, with the crash note): 0x8d5090 releases the
  universe's player singleton (0x8d5152) before its last two updates of the objects (0x8e7c90). Players 2..N are
  U::Player objects that outlive it, and their member flushes hand what they collected to 0x719e90 with the gone
  player, which reads it without a check (4 Dec: player 2's X4 crashed at 0x719f77 when its window was closed). The
  four flush calls (0x725d13, 0x727533, 0x7283a3, 0x7294e1) go through a guard that hands nothing while the player is
  gone (`EXIT_NOTE what=player_gone` in the crash note, the first four times).
- A call site rewritten while X4's threads run (lockstep_nav_mesh.h nmesh_split_cas): a 5-byte call whose
  displacement crosses a 16-byte block (9.00: the nav mesh builder's generate call 0x108793c and the gather's link
  0x1088c5d) cannot change in one CAS, and two CASes in turn leave a torn displacement for a moment (4 Dec, a
  4-client run: client 3 crashed at the gate's stop executing X4's 0x108bb90 + 0x10000000 from 0x108793c, the low
  three bytes X4's again and the high byte still the stub's). Such a site is rewritten the way code is patched under
  running threads: a jump to itself over the call's first two bytes, every processor serialized
  (FlushProcessWriteBuffers), the far block, serialized again, then the call with its new near bytes. The stubs page
  stays executable while stubs are written.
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

## The UI between the steps (1 Dec, after the user's 0.24 test; the boxes built 1 Dec, the map and menus 2 Dec)

What the user saw at about 60 fps with the midstep frame: the HUD's square boxes, the map's icons and camera, and the
map's drag and zoom moved at the step rate (about 29 Hz, uneven when steps are busy). The extra frames run slot 10 only
("Unchanged limits" above): slot 4 (input) and slot 6 (UI::CUIController::Move, every Lua onUpdate) run once a step.

Built: `lockstep_hud_boxes.h` (native_gate_hud_boxes, a default). In every slot 10 call the target system's boxes go to
that frame's projections (its own script's placement, re-run for the positions only, in its own Lua; HUD_BOXES status).
It covers the flight HUD's boxes and icons, not the menus or the map. That Lua state ends when the player leaves the game
(the Escape menu's Exit to main menu or Quit: X4 closes the target system's state while frames still run); 0.25.2
called into the closed state in the next frame and X4 crashed (3 Dec). A sentinel in the state's registry, whose `__gc`
`lua_close` runs first, now forgets the state (HUD_BOXES `closed=`), and a frame reads the state's head before any call
(`gone=`, the module off).

Built (2 Dec): `lockstep_ui_frames.h`, `native_gate_ui_frames` (a session default; `'observe'` measures only; stop
reason 244). What the plan above assumed and the binary says otherwise:
- The map's camera does not move in slot 6. The map is a U::HoloMap (0x2c2cee0), a scene AddHoloMap hangs into the
  player's room, moved by the world tree in slot 3 (HoloMap slot 674, 0xe18f30): the pan from the cursor (0xe1d030),
  the map keys and the zoom target (0xe1d810), the camera's damped approach to its targets (0xe1e230), then its
  children. Its time step is X4's real time (0x6b60e40) against holomap+0x2c8, and FrameTick advances real time by the
  fixed step only: nothing between two steps. The map camera (U::HoloMapCameraMovementController 0x2c3fba0) reads the
  holomap's centre, rotation and distance; its view bank is refilled in slot 3 (0x9799f0) like every listed camera's.
  StartPanMap, StopPanMap and ZoomMap (the Lua's mouse and wheel events, slot 6) only set the grab point and targets.
- The cursor needs no input pass: X4's window procedure (0x12aea30, main thread) writes XIn::Mouse's position (+0x248,
  +0x24c) at each mouse message, so it is current in every frame. Buttons and the wheel become events in slot 4
  (XIn::Base::Move 0xdcc80), which also dispatches the flight contexts and feeds the stock capture: it stays the step's.
- The gate's probe is the UI's onUpdate: a second slot 6 per step would run its per-step frame twice.

So in a render-only or midstep frame, while X4's own test says a fullscreen menu is displayed (0x8cd710; the map is
one) or a map camera is listed, at the entry of slot 10's wrapper (after the camera pre-pass, before any display swap),
with the thread's word on the render stream:
1. each map camera's holomap runs X4's own Move to the frame's display time (base + s T, s = rmid_s or the render-only
   frames' 'gap' clock), by setting +0x2c8 for the call and to the frame's time after it, so every step still adds up to
   one step of the map's motion; in the view scope (rid_scope: local runtime IDs, the view's attention answers). Then its
   bank is refilled by X4's 0x9799f0 into the READ bank, which this frame's slot 10 draws;
2. while a fullscreen menu is displayed (never for a HUD map), slot 6 runs through its own entry (the gate's wrappers: presentation scope, own-predict's HUD scope, the UI replay's
   depth) with `gate.ui_frames_extra()` = 1: the probe's onUpdate then runs the chat's box only and returns before the
   menu block, the notices and its frame (records, captures, census, digest).
The audit of what runs in slot 6 per call: the UI replay's captures go to the queue the next step's probe frame takes
(`uirep_take` stamps the tick it takes them in); the UI guard refuses per call; the UI's allocations take the ui list
(UI::CUIController::Move's body on the stack; the probe's flag is not set); evaluations are blocked (view_ui slot 6, the
view scope for the map); ui_lazy blocks the UI's lazy container queries per call (Lua or the map's display sites on the
stack) and the map's refresh of shown ships (0xdcaa00) always; ui_holds never reaches the traffic network; the HUD zone and
gate-transit passes (pres_ui_move) and own-predict's HUD scope are presentation, undone at the entry's return. Not run:
slots 3 and 4. A click, a key or a wheel step reaches the UI at the next step (at most one step later than X4 would);
what follows the cursor (the drag, hover, sliders) and what a step only starts (the zoom's and pan's approach, the menus'
wall-clock animations) moves in every frame. The map's icons keep the step's view caches (BuildCache is slot 3's): they
stay where the world is while the camera moves over them.

Measured in every slot 10 call, also with `'observe'` (the A/B's other side): UI_FRAMES `map=` frames with a map camera
per kind (step/render/mid), `moved=` those whose drawn map picture changed, `age_us=` the age of the map picture at its
draw (this step's slot 3, or the extra frame's own refill), `menu_steps`/`passes` (UI updates), and per status window
`map_fps_x10`, `ui_fps_x10`, `win_age_us`.

The live A/B: `tools/dev/action_tests.py run mapdrag` (one client opens the map, a thread of the run drags across it by
window messages to that client alone, the plan zooms it by the map's own wheel handlers, ten minutes; then the player
information menu with the pointer over it; window captures of that client by gfxcapture), once with
`--set "native_gate_ui_frames='observe'"` and once with the default.

The budget (from the first live ON run): the map's Lua made the UI pass 5 to 6.5 ms. Inside the midstep that is the step's
own MoveWorker time: with the pass in every midstep the steps fell behind (27.8 a second), the midstep's rule skipped more
than half of them and fewer frames were shown (1.48 per step against 1.93; the map's window updates 33 a second against
52). The map's own part costs 10 to 13 us. So a midstep runs slot 6 only when the last step's own busy time, its slot 10,
the pass's moving-mean cost and 1 ms fit one tick and the steps are not behind (`skips=budget`); it always runs the map's
part. Render-only frames (idle time) run both.

Measured (2 Dec, two clients on this PC at 150 ms, the pinned 9.00 install, action test mapdrag on client 2: ten minutes
of window-message drags and wheel steps on the map, then 90 s of the player information menu; DLL b925b88c for the observe and
full-pass runs, b7e2c6d6 for the budget run; the observe run on the Steam 9.00 install before its update, the other two on
the pinned copy C:/x4-900-pinned):

| | observe (before) | full pass in every extra frame | budget rule (built) |
| --- | --- | --- | --- |
| map picture changes per second (gate, median of 2 s windows while it moved) | 29.1 | 39.5 | 59.9 |
| map picture age at the draw (median) | 22.5 ms | 12.5 ms | 7.4 ms |
| map area changes per second (window capture of its hexes, 20 s) | 29.5 of 52 updates | 33.0 of 33 | 55.9 of 56 |
| frames shown per step, map phase (RENDER_PRESENT) | 1.93 | 1.48 | 2.00 |
| present interval p50 / mean | 17.0 / 18.5 ms | 20.5 / 25.2 ms | 17.0 / 16.7 ms |
| midstep frames drawn / steps | 18,015 / 23,958 | 11,044 / 24,078 | 23,527 / 24,078 |
| UI updates per second, information menu | 28.9 | 28.9 | 34.8 |
| UI pass cost (mean) / map part | - | 5.6 ms / 12 us | 4.9 ms / 10 us |
| speed (x real time) | 0.89 | 0.87 | 0.93 |
| census | 23,919 ticks equal, 13 world captures | 24,018, 13 | 24,045, 13 |

Extra frames that drew a changed map picture: none before (only step frames: 15,656 of 18,095); with the budget rule
17,597 of 17,840 midsteps and 76 of 154 render-only frames. The render word took no draw from any pass (rng_steps=0).
The speed differences are within what other runs on the shared PC cause (the observe run shared it with another X4).
The menu's UI gain is small: its Lua (about 5 ms) fits few busy steps' budgets; a menu in a light scene, and every
render-only frame, gets the pass.

Both X4 builds (3 Dec, after the merge of 0.25.1 and the port to `lockstep_builds.h`, DLL 3cd33d00; the same mapdrag
at 150 ms): the pinned 9.00: the map 59.9 changes a second (median), 7.4 ms old at the draw, the map area 56.2 a second
in the window capture, UI updates 45.5 a second, 0.92x real time, census equal at all 23,993 ticks (13 world captures);
the Steam hotfix 634655 (X4_BUILD unmapped=0): 59.8 a second, 7.5 ms, 55.1 in the capture, UI 43.0 a second, 0.91x,
census equal at all 24,122 ticks (13 captures).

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

## The frames as shown: RENDER_PACE, and the display clock (3 Dec)

**RENDER_PACE** (`lockstep_render_display.h`, a status row whenever `native_gate_render_fps` is on; display measurement only)
pairs every slot 10 call's drawn time D = N + s (steps) with the present that shows it (`rmid_present_mark`): a midstep's
frame with a midstep present, any other with the next FrameTick's present, in drawing order (a cancelled midstep's frame is
dropped and counted). Per shown frame: the drawn advance a = D_k - D_(k-1), the real interval i = (P_k - P_(k-1)) / T, and the
drawn speed a / i (1: the picture moves with real time; a game at 0.85x real time shows 0.85 when smooth). An interval over
250 ms (a save, a load) or a jump starts anew. Per status window (`w_*`) and since the start: frames, the mean interval, the
advance's mean, p10/p50/p90 and standard deviation, the speed's p10/p50/p90, the judder rms (a - i), stalls, and per frame
kind how late its real present came against the clock's estimate (`late_us` step/render/mid). `RENDER_DISPLAY judder_x1000`
(24 Nov) takes the presentations from the plan and is cumulative from the load, which one periodic save dominates.
`tools/dev/render_pace.py LOG first last` pools the windows of a tick range; the spread reported below is the
median over the windows of (p90 - p10) / p50 of the drawn speed.

**The clocks** (`native_gate_render_clock`, `lockstep_render_display.h`). 'gap' (the default): s anchored at each step: the
step's own frame at 0, its midstep at 0.5, render-only frames by their start. When the step keeps the tick that follows the
paced cadence exactly; when the game is behind real time the midstep is skipped (its adaptive rule) and every frame is a step
frame, so the drawn time advances one whole step a picture whatever the time between pictures. 'steady' (24 Nov) runs one
clock at the tick rate and pins at the clamp when the game runs slower than real time. 'smooth' (3 Dec, `rdisp_smooth`, opt-in):
one clock at the steps' measured rate (rmid_period), each frame advanced by its presentation's interval from the previous one
and pulled toward N + 0.5 by 0.04 of the difference (two frames a step settle at 0.25/0.75, the advance 0.5 within 1% at any
step rate); its presentations are estimates (`rdisp_present_smooth`: a midstep's due time, a step's picture at the next pace
deadline or the next frame's start) corrected per frame kind by the measured lateness (RENDER_PACE late_us). 'auto' (opt-in):
gap while the last second's mean step period is within 105% of the tick (back under 102%), smooth while it is over.

**Measured (3 Dec, this PC, 150 ms; drawn speed per window p10/p50/p90 and (p90 - p10) / p50; `tools/dev/render_pace.py`):**

| take | clock | speed p10/p50/p90 | spread | judder rms (steps) |
| --- | --- | --- | --- | --- |
| solo battle, paced (29.7-29.9 steps/s, two frames a step), b3 'pass' | gap | 0.953/1.015/1.046 | 0.095 | 0.089 |
| the same, another run | smooth (b3, estimates as rdisp_present_at) | 0.828/0.984/1.171 | 0.349 | 0.114 |
| the same, another run | smooth + late_us calibration (b4) | 0.765/0.984/1.171 | 0.418 | 0.125 |
| two clients, the battle, behind (22.5 steps/s, one frame a step), b1 | gap (both) | 0.640/0.765/0.859 and 0.609/0.765/0.984 | 0.29 / 0.32 | 0.43 / 0.44 |
| the proof (proof-b6, full plan) battle scene, behind (25.1 steps/s), client 1 / client 2 | auto (= smooth here) / gap | 0.703/0.921/1.078 / 0.734/0.953/1.046 | 0.317 / 0.327 | 0.29 / 0.31 |

No clock drew more evenly than gap. When the step keeps the tick, gap's half steps already match the presents (spread 0.1);
the smooth clock's presentations are estimates made in slot 10, before the main thread's gate work, permit and pace hold decide
when the picture is actually presented, and their errors (a midstep's timer lateness, the mass traffic join on every other
tick: pre_us 4.5 against 2 ms) put more jitter into the drawn advance than they take out; a per-kind mean correction
(late_us) does not remove it. Behind real time both give the same spread: the drawn advance can follow the steps' measured
rate, but each picture's present still waits for its own step's end, and that is what varies. So 'gap' stays the default and
'smooth'/'auto' stay opt-in A/B clocks. What would make the pictures even is evenly spaced presents (holding a step's
present to a cadence a frame behind, the 'small presentation buffer'), which moves when FrameTick presents and was not built.
In the proof's quiet and wharf scenes the two clients differ by role, not by clock (client 1, the one with spare time,
drew 7% more render-only frames, whose offsets clamp at the gap's end: stalls 8.6% against 1.7%), so a same-take A/B of
two clients compares like with like only where neither waits for the other.

**'best', the gate's own clock since 9 Dec.** In a fight the dynamic rate holds the tick at 20 a second while the MoveWorker
needs 20 to 48 ms of each 50 ms step. So a step's picture is presented 27 to 55 ms after its FrameTick, and gap draws it at
s = 0 whenever that is: the drawn time jumps by however much the busy time varies. In a fight on 9 Dec (RENDER_PACE windows
of 240 ticks over the combat) gap's judder was 0.055 to 0.18 steps rms and the drawn speed p10/p90 about 0.67/1.27. The steady
clock can place the step's picture by its estimated present, because the end of the step's work is known in that step's own
slot 10. A replay model fitted to those windows (`tools/dev/render_clock_replay.py`) draws:

| clock (model, 20 steps a second) | judder rms (steps) | speed p10/p50/p90 | whole-scene judder in a full-yaw turn |
| --- | --- | --- | --- |
| gap | 0.111 | 0.71/1.01/1.35 | 6.6 px |
| gap with each kind's bias taken out | 0.107 | 0.77/1.00/1.37 | 6.4 px |
| steady on the estimates | 0.075 | 0.73/1.05/1.47 | 4.5 px |
| steady + each kind's measured lateness | 0.050 | 0.82/1.00/1.25 | 3.0 px |

Over every variation tried (gate-work noise, late permits, present-time noise, busy spread 3 to 9 ms, 30 Hz) the last one
draws 0.05 to 0.12 against gap's 0.08 to 0.16. But the 3 Dec measurement above says estimates can be worse than any model.
So 'best' trusts neither clock. Both are worked out for every picture. A present's time does not depend on what was drawn, so
each present scores both clocks on the real presents: the moving mean square of drawn advance minus real interval, over
about 256 pictures. The other clock is drawn once its score is under 0.8 of the drawn one's for at least 600 pictures.

'best' starts on gap. A switch to steady continues from gap's drawn time; a switch back draws gap's at once.

`native_gate_render_clock = 'gap'` draws as before. RENDER_PACE `best=pick/switches/frames gap/frames steady/rms gap/rms
steady` (x1000) is the live A/B in every session. Cost: one pace peek and a few operations in slot 10 (under a microsecond a
frame); the score sits in the present's accounting.

## Frames and steps (4 Dec)

**How a picture comes about.** The simulation steps at the tick rate (30 Hz) or slower; a picture is built by VBI slot 10 on
the MoveWorker and drawn by the main thread. Three kinds of picture exist:

| picture | built | drawn | when there is one |
| --- | --- | --- | --- |
| step frame | the step's own slot 10, at the end of the step | by the next FrameTick, after the gate's work for that step (the joins, the digest, the permit, the pace hold) | every step |
| render-only frame | a FrameTick with dt = 0: slot 10 alone (`lockstep_render_frames.h`) | by the same FrameTick | between two steps, while the next step is not due or its permit is missing |
| midstep frame | one more slot 10 at the pathing join, at the start of the MoveWorker's step (`lockstep_render_midstep.h`) | by the main thread, beside the step, at its due time | once a step, by the rule below |

So what a PC shows depends on how its own work for a step compares with the step period of the session:

- **Spare time** (a light scene, or a PC that waits for a slower one): render-only frames fill the gap up to the frame cap.
- **On time, busy** (the step takes about the tick): the step frame and the midstep frame, two pictures per step.
- **Behind and holding the session back** (its own work is the whole period): before 4 Dec one picture per step, the frame
  rate equal to the step rate (measured on the second test PC, 3 clients, the far-apart battle: 11.3 steps/s, 11 to 15
  pictures a second, the midstep skipped in 96% of the steps).

Between two steps nothing in the world moves by itself: every picture after the step's own would show the same world again.
The display layers move things for the length of slot 10 and put everything back before it returns:

| layer | what it moves | since |
| --- | --- | --- |
| stage 2 (`native_gate_render_camera`) | the player camera, the walking camera | Nov |
| stage 3 (`native_gate_render_motion`) | the children of the camera's zone (ships, stations, drops) | Nov |
| own-ship prediction | the own ship, ahead of the simulation | Nov |
| bullets (`native_gate_render_shots`) | bullets of the camera's zone | 24 Nov |
| foot (`native_gate_render_foot`) | the other players' figures | 26 Nov |
| radar, HUD boxes, UI frames | the radar's turn, target boxes, the map and menus | Nov, 1-2 Dec |
| stage 3 wide (`native_gate_render_wide` = true; off in the gate since 5 Dec, see "The wide stage and the runtime-ID word") | ships and bullets of the sector's other zones within 30 km of the camera; the children of the camera's own chain: the people of the room a player walks in, the turrets of the ship it flies | 4 Dec |

Not moved between the steps: limbs and animations (X4's character and animation update, slot 8, runs in step frames only:
a walking figure's body moves on, its stride does not), particle effects and engine trails, objects farther than 30 km,
objects of other sectors.

**The pacing** (`native_gate_render_pacing`, `lockstep_render_frames.h`, `lockstep_render_midstep.h`):

- The frame cap is the least of `native_gate_render_fps` (240), X4's own frame limit and the display's refresh rate; 60
  while the game window is not the foreground window.
- 'even' (the gate's): a render-only frame is drawn for the time its picture is shown; the midstep is presented in the
  middle of the hole it fills, counted from the presentation of its step's picture. Below the tick rate one step's motion
  is spread over the steps' measured period (`rmid_unit`, RENDER_MIDSTEP `unit_us`), not over the tick: before, the whole
  step's motion was drawn in the first 33 ms and the rest of the period stood still.
- The midstep while the session is behind: a PC that waits for a slower one draws it out of its wait (its own work, the
  midstep and 1 ms within 85% of the session's step period: `slack_frames`). The PC that holds the session back draws
  none: its midstep's slot 10 runs on the MoveWorker inside the step, and that PC has no wait to take it from, so every
  such picture is step time for the whole session.
- 'front' (an option, not the gate's pacing): 'even', and the window in front draws the midstep on the PC that holds the
  session back too, while its preparation costs at most 8% of the step period (`front_frames`); a window that is not in
  front then draws no midstep while behind. It came from the user's test of 'even' on 4 Dec (two clients on one PC: the
  window in front was the slower client and drew one picture per step). Measured in the far-apart battle below: twice
  the pictures on the slow client for 6.5% of the step rate. The step rate comes first, so it is not the default.
- The pass stride's phases: with `native_gate_pass_stride` 2 the traffic and region passes run every second tick and their
  join can be most of that step's period (the far-apart battle: about 100 ms with the passes, 40 without). The step
  period and the display unit are kept per phase of the stride, the step that begins takes its own phase's and the
  render-only frames of the gap after it the next one's (RENDER_MIDSTEP `phases`, `period_ph_us`). With one mean (70 ms)
  a short step's midstep came 5 ms before the next picture and a long step's at a third of its hole.
- A step that ends before its midstep picture is due hands g_semSimDone to the main loop at once; the picture stays
  flipped and the gate's waits on the main thread draw it at its due time (the pass join, the permit wait), at the latest
  before the next FrameTick (`deferred=drawn/forced early`). Before, the main thread slept until the due time with the
  step's report unsent (22 to 35% of the midsteps in the far-apart battle).
- No extra frame starts beside a running traffic or region pass (`rf_pass_running`; RENDER_FRAMES `pass_live`, expected
  0): the frames' places already rule it out (a render-only frame after the gate tick's join with the kicks held, a
  midstep inside the next step before its kick). Why it matters: X4 code a frame runs may ask live objects for their
  transforms, and U::PlayerController's transform at a time (vtable slot 6, 0xd8a680) keeps a time-keyed map (+0x2a0)
  that it reads, inserts into (0xe7bc20) and clears (0xe4d8b0) without a lock; the gate's pass hooks reach that map
  through GetTransformRelativeTo (the 4 Dec crash in MassTrafficUpdateTask). The main thread's part of an extra frame is
  FrameTick's own flip and draw only: no transform calls.
- 'frames': the midstep while behind whatever it costs (a measurement). 'classic': everything as before 4 Dec (the A/B).

**The measurement** (`native_gate_render_smooth_watch`, `lockstep_render_smooth.h`, reads only; `tools/dev/render_smooth.py`).
At each step's slot 10 it samples the simulated pose of the camera, the camera zone's children, the other zones' children
within 30 km (the layers' reach), the children of the camera's chain and the step's bullets of the camera's sector within that reach; in every slot 10 call it reads the pose each is
drawn with (through the pose block slot 10 reads, the display layers' swaps included). Per class (RENDER_SMOOTH_CAT):
objects that moved in the step, the share of frames in which a moving object was drawn where the frame before drew it
(`still`), the share of a step each frame shows (a histogram), the judder against the display clock, the largest jump in
metres and milliradians.

**Measured (4 Dec, live, the second test PC, 2 clients on one PC, 150 ms round trip, pinned 9.00, the players in different
sectors; ticks 1500 to 6300 of the far-apart battle; `.local` runs b3 / a3, DLL of the afternoon without the phases and the
deferred draw).** Both runs in sync to their last tick 6341 (no desync, no error rows, no drops); the world, runtime-ID,
sample and identity digests of the two runs are equal at all 90 digest rows (their inputs differ, so the input-dependent
ones do not compare).

| | before ('classic', 60 cap, camera zone only) | 'front' + stage 3 wide |
| --- | --- | --- |
| steps a second | 14.25 | 13.32 (-6.5%) |
| pictures a second, client 1 / client 2 | 21.4 / 14.6 | 26.6 / 26.3 |
| pictures per step | 1.50 / 1.02 | 2.00 / 1.97 |
| present interval p50 (p99 100 ms in both) | 35.5 / 47.2 ms | 36.2 / 37.8 ms |
| midstep frames of 6,342 steps | 701 / 780 | 6,032 / 6,003 |
| camera zone's objects: judder (steps, rms) | 0.343 / 0.232 | 0.284 / 0.097 |
| other zones' objects in reach: share of object-frames standing still | 35.2% / 2.1% | 10.0% / 4.2% |
| camera turn: judder | 1.265 | 0.829 |
| largest jump of a camera zone object in one picture | 98 m / 126 m | 93 m / 125 m |

What the numbers say. The step rate of that battle is set by the PCs' own work (a step's own work 33 to 63 ms, and every
second tick the traffic and region passes' join, about 60 ms), so both clients are "behind and holding the session back".
Before, the slower client drew one picture per step. With 'front' both draw two, and the step rate falls by 6.5%: the
midstep's slot 10 on the MoveWorker (3.2 to 4.0 ms a step with the measurement's sampling, about 2.5 without) and, in that
DLL, a main-thread sleep to the picture's due time in a quarter to a third of the steps (gone since). The largest jumps
are single objects at their creation or a zone change, not the frame-to-frame motion (p50 of a step's share per picture:
0.97 -> 0.5).

**Measured, the final DLL (4 Dec evening, live, this PC, 2 clients on one PC, 150 ms round trip, pinned 9.00; the highway
scene `action_tests.py run localhw`: each player rides a local highway end to end in its own cluster, player 2 with the map
open; ticks 900 to 5400; the measurement's sampling on in all three runs; single runs one after the other).** The scene
runs behind on that PC (about 20 steps a second). The window of client 2 was recorded from the moment its map opened
(`--capture`, the window only, a hash per delivered picture).

| | before ('classic', 60 cap, camera zone only) | the defaults ('even', stage 3 wide) | the option 'front' |
| --- | --- | --- | --- |
| steps a second | 21.25 | 22.20 | 19.20 |
| pictures a second, client 1 / client 2 (the gate's count) | 25.2 / 22.5 | 28.9 / 24.9 | 40.6 / 38.8 |
| different pictures a second in the recorded window (client 2) | 22.2 | 24.2 | 37.5 |
| time between two different pictures in the window, p50 / p90 | 33 / 67 ms | 33 / 67 ms | 17 / 33 ms |
| midstep frames | 255 / 224 | 560 / 436 | 5,281 / 5,302 |
| other zones' objects in reach: share of object-frames standing still | 15.9% / 7.2% | 0.2% / 0.1% | 0.4% / 0.3% |
| camera turn: judder (steps, rms) | 2.00 / 2.12 | 1.86 / 2.04 | 1.15 / 1.19 |
| extra frames started beside a running pass (`pass_live`) | 0 | 0 | 0 |
| in sync | all 5,867 ticks | all 5,430 ticks (see below) | all 5,739 ticks |

The defaults cost no steps there and take the standing still out of the other zones' objects; the pictures a second rise
only a little, because a PC that is behind draws one picture per step under 'even'. 'front' draws two and the window shows
it (37.5 against 22 to 24 different pictures a second), for 10 to 14% of the steps in that scene: an option. The gate's
count and the recording agree within a picture a second (the recording starts later in the run). The run of the defaults
ended at tick 5430 with a crash of client 2 on a thread of X4's passes (access violation at 0xe7bcc0, the insert into a
player controller's pose map): the call path of the pose race that the pose copy of the pass hooks closes, a change this
tree's base did not hold yet. One crash in three runs says nothing about whether the extra frames make that race likelier.

**Measured on the rc3 base (5 Dec, live, the second test PC, 2 clients per run, 150 ms round trip, pinned 9.00, the
players in different clusters; this tree merged on rc3, DLL ce639c76).** Each row is one pair of runs side by side on two
slots of that PC, started 20 s apart, so both saw the same load from the other sessions there. That matters: the same run
alone moved between 21 and 27 steps a second that night with the PC's other work, so single runs one after the other
compare nothing. "Before" is the 60 cap, 'classic' pacing and the camera zone only; "the defaults" is what the gate does
by itself ('even', stage 3 wide; a 240 Hz display assumed, the test windows have none).

| scene (ticks counted) | | before | the defaults |
| --- | --- | --- | --- |
| far-apart battle (1500 to 6341), the measurement off | steps a second | 20.75 | 21.12 |
| | pictures a second, client 1 / client 2 | 25.5 / 20.8 | 26.2 / 21.3 |
| | midstep frames / render-only frames, client 1 | 0 / 1,137 | 27 / 1,150 |
| walking, `action_tests.py run rooms --apart` (900 to 18041), first pair | steps a second | 26.82 | 26.00 (-3.1%) |
| | pictures a second, client 1 / client 2 | 31.1 / 33.6 | 29.5 / 36.7 |
| | other zones' objects in reach, client 2: share of object-frames standing still | 13.5% | 0.0% |
| | the same objects: judder (steps, rms) | 0.263 | 0.030 |
| walking, second pair (an hour and a half later) | steps a second | 26.05 | 25.55 (-1.9%) |
| | pictures a second, client 1 / client 2 | 27.4 / 32.6 | 26.7 / 35.3 |
| | other zones' objects in reach, client 2: share of object-frames standing still | 16.3% | 0.1% |
| | the same objects: judder (steps, rms) | 0.287 | 0.045 |
| local highways, the map open, `run localhw` (900 to 10841) | steps a second | 27.71 | 27.80 |
| | pictures a second, client 1 / client 2 | 51.5 / 49.6 | 54.4 / 52.5 |
| | midstep frames / render-only frames, client 1 | 7,691 / 900 | 5,550 / 4,026 |
| | other zones' objects in reach: share of object-frames standing still | 37.0% / 35.3% | 0.2% / 0.3% |
| | the same objects: judder (steps, rms) | 0.440 / 0.432 | 0.240 / 0.180 |

All ten runs of the five pairs, and five single runs of the same trees, stayed in sync to their last tick (6,341,
18,041 and 10,841 ticks): no desync, no drop, no error row, `pass_live` 0 on every client, no status row cut. The walking
and highway runs' own reports agree: the readings both clients took are the same, and the world, records and inputs agree
at every tick logged.

What the numbers say. The defaults' gain is in what moves between two steps: the ships of the sector's other zones no
longer stand still for a third of the pictures. The number of pictures rises by 2 to 6% in the battle and on the highway
and the step rate is not touched there. Walking is the one scene with a cost: 3.1% and 1.9% of the steps in two pairs,
with the slower client (client 1, in the other cluster's station) drawing about one picture a second fewer and client 2
about three more. Which part of the defaults costs it was not separated. A candidate is stage 3 wide's own walk: on
client 1 it went through 61 zones a step and found nothing within its 30 km (RENDER_WIDE `walked`, `items=0`), work
without a picture gained; a list of the zones in reach kept for some steps would take it away (not built). In that
walking scenario player 2's scripted walk does not reach the transporter pad in any run (before and defaults alike);
player 1's chain completes. That is not the pacing (see docs/PLAYTEST.md).

The fourth pair was 'front' against the defaults in the battle: 25.15 against 25.37 steps a second and 32.2 / 25.8
against 32.5 / 27.7 pictures a second. On that PC the midstep's preparation cost more than the rule's 8% of the step
period, so 'front' drew 66 and 75 of its pictures in 6,341 steps: the pair says nothing for or against it. The numbers
that do are the two tables above (twice the pictures for 6.5% and for 10 to 14% of the steps).

**The wide stage and the runtime-ID word (5 Dec; cause found 6 Dec: not the wide stage).** On 5 Dec `action_tests.py run rooms
--apart` had the two clients' runtime-ID word apart on 65 ticks from 12,289 with the wide stage on and the cap at 240, and not with
either off, so the stage went off in the gate. The runs with it off were no controls: their worlds had parted from the others'
by tick 200 (other inputs), and the greeting that split never happened in them.

The cause is in X4's character code (`lockstep_character_play.h`, "What a body draws for its looks"): the last block of
BodyClass::Move starts a small idle animation on a person and draws the time of the next one from the person's random word of
the tick, only while a distance that the person's drawing writes is under 8 m, so each client decides by itself. NPC::Move
then draws the time of that person's next greeting test from the same word. One draw more on one client moves the tests to
other ticks there, unseen until one ends in a greeting: then the greeting's cues take their runtime IDs on other ticks.
The "in sync" of a run says little about it; the greeting tests that ran on one client only do (BODY_POSE_ROW).

| rooms --apart, 2 clients, 150 ms, 9.00 (live, 6 Dec) | greeting tests on one client only | greeting-time and animation-pick draws that differ | runtime IDs apart |
| --- | --- | --- | --- |
| wide on, rc3 10328c078 (wa1) | 230 | not watched | 9 ticks |
| wide off, rc3 10328c078 (wo1) | 60 | not watched | 0 |
| wide on, meetpose f4f7997f9, the fix off (gx0, 17,686 ticks) | 16 | 17 Moves, 2 people | 0 |
| wide on, meetpose f4f7997f9, the fix on (gx1, 17,280 ticks) | 0 | 0 of 42,636 | 0 |

In gx1 one client alone drew a look right before a greeting time three times: both clients then drew the same time. In gx0
they did not. The stage stays off (`native_gate_render_wide = true` asks for it) until its gain is measured again; the tables
above that say "the defaults" were measured with it on.

**'far', the gate's own since 9 Dec.** In a fight at 20 steps a second every ship in another zone was drawn at its step pose.
It stood still for the two or three pictures of a step, then jumped a whole step (bullets there: 4% of the bullets noted in
that fight). A fighter at 250 m/s crossing the view jumps 12.5 m a step: about 17 px at 1 km, 9 px at 2 km, 6 px at 3 km
(1370 px/rad, a 1920-pixel view). The clock's judder of the whole scene in a hard turn is 3 to 7 px against that, so this is
the largest single jerk wherever a fight spans zones. 'far' moves the other zones' ships and bullets within 30 km. It leaves
out the camera chain's children: the people of the own room and the own turrets, the part that puts people near the camera,
where the character code reads a distance their drawing writes. `native_gate_render_wide = true` is both parts, `false` the
camera zone only. RENDER_WIDE `on=2`, `items=` (the far ships drawn), `walked=` (the zones looked at per step).

**Where more pictures could come from (not built).** On a PC that holds the session back a step's period has two parts
(the rc2 proof run of 4 Dec, 3 clients, the far-apart battle, 11.3 steps a second, per step): the MoveWorker's step, 44 ms,
and the wait for the traffic and region passes, 43 ms in the mean (17 ms the median, 91 ms the 90th percentile: the
passes run every second tick). In that wait the main thread and the MoveWorker do nothing and the screen holds one
picture. Every picture the gate can build today is one more slot 10 on the MoveWorker with the display layers' pose
swaps, which must not run beside the passes or beside the step, so on such a PC it is step time (the 'front' numbers).
Two ways around it, both open:

- Slot 10 in the passes' wait. It needs proof that nothing a pass thread reads is among the poses the layers swap for
  the length of slot 10. Since the pose copy of 4 Dec the pass threads no longer ask the view points; the other reads
  (zones, lanes, field stores, X4's own code in the two tasks) are not audited. A miss is a desync, so not without that
  audit.
- The last picture drawn again with a turned camera, on the main thread, render data only (no simulation state at
  all, so no desync risk). Read from the 9.00 image on 4 Dec, not tried: every render camera has a block that slot 10
  writes (0x983a00, 0xf414c0, copied to the camera object +0x10; the projection at object +0x150) and that the draw
  reads on the main thread (0xf8e740: per instance (M V) x projection); the view matrix itself is baked into every
  instance by slot 10. A rotation folded into the projection of the main view's cameras before 0xf9ff40 would turn the
  picture. To draw one buffer twice the per-view clear after a draw (0xf89fc0 at 0xfa0133) has to wait for the last
  draw. Known costs: holes at the screen's edge (slot 10 culls for the unturned camera), the shadow and monitor
  cameras must stay, temporal anti-aliasing and motion vectors, the HUD does not turn.
