# Render-only frames: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/render/render_frames.h`. Newest last. Background: reports/LOCKSTEP-RENDER-FRAMES-20261101.txt,
docs/PIPELINING.md "Frames and steps".

## 1 Nov: how X4 builds a frame (9.00, read in the binary)

The main loop calls FrameTick 0xfa2d70 once per frame (the gate's hook sits on that call). FrameTick advances game,
real and unpaused time by dt only when dt > 0 (0xfa330f: a comisd/jbe skips the whole block), publishes the view cache
index, flips the render lists, releases the MoveWorker (g_semSimStart) and draws the previous frame's lists while the
MoveWorker builds the next frame. With the gate's dt patch (0xfa3302 nop'd) dt is the word 0x6adfc60
(g_movieCaptureFrameTime), which only FrameTick reads; the other three references write it from the movie-capture
options.

The MoveWorker frame (MoveWorker::Run 0xef4400): the Gravidar publish (moved into the pathing kick by the gravidar
module), the wait for g_semSimStart, the pathing kick (path_release), the thread's game time, the camera view-block
reset, VBI slots 0..16 from g_VbiTable (a NULL entry is skipped, 0xef469b), the sound accumulator (game time minus the
last frame's: nothing at a zero difference, 0xef46bf), g_semSimDone, then the mass traffic and region kicks (each only
when its task's ready byte is set).

## The render-only frame

One more FrameTick between two steps, with:

- the dt word 0.0 for that one call: no game, real or unpaused time advance (X4's own zero-dt path); put back to 1/hz
  before the call returns to the main loop;
- every g_VbiTable entry except slot 10 (GameRender::Move: UI, character and camera render banks) set to NULL for the
  gap and put back by compare-and-swap before the next step. No universe update (slot 3), input dispatch (4), UI and
  probe (6), animation (8), sound (9), jobs (11), Steam (14) or timers (1) run. So local input waits in X4's own queue
  for the next step's slot 4 (nothing is consumed, lost or seen twice), and the probe's frame stays once per step;
- the pathing kick skipped (path_release returns at once: no pass, no join, no per-step gate work); the mass traffic
  and region ready bytes held at 0, so the frame's tail kicks start no pass (the stride's own mechanism, mass_traffic);
  the Gravidar publish a no-op (gravidar module).

Slot 10 runs inside the render RNG split (its draws stay on the private render word), its effect objects take IDs from
the view lists (native_gate_runtime_ids_local), and its presentation scope works per call (pilot_present). The main
thread draws and presents as in any frame; X4's own frame limit (frameratelimit / frameratetarget, the globals
0x6adfbb0 / 0x6adfbb4 read by PresentAndFrameLimit at 0xfa2ca1) still holds.

Required, else no render-only frame (`ready=0 missing=<what>`): boot mode with the gate's dt word, protocol 4 or 5,
serial pathing (the pathing kick hook), the Gravidar move (radar serial), the render RNG split, mass traffic and region
pass 'sync', and no portable or diagnostic transport.

## When a frame is drawn

After the step's report is sealed and sent, the gate plans with the held permit and the pace deadline of the next step
(gate_pace_peek). A render-only frame starts no earlier than one frame interval (1/min(native_gate_render_fps, X4's
frame-rate target)) after the previous frame, and only while it is expected to end before the deadline (estimate: a
moving mean of the measured frames). A missing permit after the deadline keeps the screen alive at the same rate
(counted `late=`; the step then waits for at most one frame). While the permit is missing the socket is only read
between two frames, so a late frame keeps the 60-a-second spacing it was measured with, whatever the cap.

The step itself runs as before: permit taken, pace hold, FrameTick with dt = 1/hz. Every gate entry still runs the
gate's checks; the per-step work (joins, created identities, the report, the digest) runs once. Each gap entry checks
that game, real and unpaused time, the dt word and the masked table are as left (fail closed: stop 182, why=). The
stop puts every entry, the dt word and the holds back. A joiner before its handover takes its steps as fast as they
come, without render-only frames in between.

## 4 Dec: pacing

`native_gate_render_pacing` (docs/PIPELINING.md "Frames and steps"):
- 'even' (the gate's own value): the frame cap is also the display's refresh rate and, while the game window is not
  the foreground window, 60 a second. A render-only frame is drawn for the time its picture is shown (the next
  render-only frame's start when one more fits before the step, else the step's due time). The midstep frame is drawn
  from the presentation of its step's picture and placed in the middle of the hole it fills; the midstep stays on a PC
  that is not the one holding the session back (render_midstep).
- 'classic': as before 4 Dec (the A/B): the cap is native_gate_render_fps and X4's own limit; a render-only frame is
  drawn for its start + max(interval, estimate); the midstep from its step's FrameTick start at half the period.
- 'frames': 'even', and the midstep also on the PC that holds the session back (frames before steps; a measurement).
- 'front': 'even' with the midstep of the window in front on the PC that holds the session back (an option: it costs
  steps, 6.5% in a far-apart battle).

A display that reports less than 50 Hz (0, 1, a remote session's) sets no cap. A step period of up to 8 ticks is a
period (3.75 steps a second at 30 Hz), a longer one a stall (a save, a load, a join). 'classic' keeps 2: below 15 steps
a second it noted no period at all, so the midstep's rule and the display clock ran on the last values from before the
scene got slow.

## 4 Dec: no frame beside a running pass

The X4 code a frame runs (slot 10, the map and UI pass) may ask live objects for their transforms, and
U::PlayerController's transform at a time (its vtable slot 6, 0xd8a680) keeps a time-keyed map (+0x2a0: lookup, insert
0xe7bc20 and clear 0xe4d8b0, without a lock) that the gate's pass hooks reach through GetTransformRelativeTo (a crash
in MassTrafficUpdateTask). The display layers also swap pose blocks in the view bank the passes read. The frames'
places rule it out (a render-only frame after the gate tick's join with the kicks held; a midstep inside the next step
before its kick); `rf_pass_running` is the check at both: such a frame is not drawn, and the look is counted
(`pass_live`, expected 0).

## 6 Dec: a hung frame no longer stops the frames for good

A frame that hung (a load, another window) now counts as three of the usual ones in the moving estimate. One frame of
200 ms had put the estimate past every gap, so no frame was drawn in one any more and none was ever measured again
(31 ms for good in a live game). While no frame is drawn the estimate also fades towards 3 ms (1/64 a step), so frames
are tried again in time.

## Resends only while the permit is missing

As in the waits (lookahead_wait, adapt_wait): a report is resent only while the step's permit is missing. With it
held, the window's later reports are in flight, not lost; resending them anyway cost thousands of resends and stale
permits in one run.
