# Display clock: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/display_clock.h`. Newest last.
The design and its proofs: docs/PIPELINING.md "The display clock".

## 7 Dec: why (the fx clock diagnostic)

In lockstep the game time moves once a step while VBI slot 10 draws every frame. In the midstep and the render-only
frames (FrameTick with dt 0) every X4 clock stands still, so what X4 animates from the game time advanced in 59-60% of
the drawn frames only (40-51% of the frames frozen in two measured runs). Object positions are already drawn at the
frame's display offset (render_display), and the long-range scan's ring reads that time (scan_long). This module gives
the same time to named draws: for the length of one call of such a draw, on the MoveWorker inside slot 10, the
thread's game time (TLS+0x300) is the frame's display time, then it is put back.

## Not the whole render call

Below the render call X4 writes state the simulation shares: PlayerController::GetTransform 0xd8a680 fills a
time-keyed pose cache, without a lock, that the mass traffic pass reads; animation samples fill the sequences'
caches; an object's timed influences sweep (timed_sweep). So a draw is audited first: it reads the time and draws,
and nothing else of the world is written below it at that time. The named draws are vtable slot wrappers:

| Draw | X4 | Why it is safe |
|---|---|---|
| effect | U::EffectObject slot 693 0xd79d40 | shown from its start on and scaled by its fade (slot 862 0xd7a230: (time - start) over the fade-in +0x270, and before the end +0x260 over +0x274); below it the fade, 0x153980 (hidden at a time: a read) and 0xd7b280 (its scale), then Positional slot 693 (the draw's queue). Explosions, impacts, the scan pulse. |
| glow | XGfx::GlowRenderParam slot 6 0xf54980 (vtable 0x2b32718) | a glow's flicker, drawn again when the time passes its next flicker time (+0x48, the param's own render data, read by no simulation), drawn from the render's own word (TLS+0x318, render_rng) |

Left on the step's time, each needing its own audit first: a ship's or station's draw (Positional/Controllable slot 693
0x751770: its fade, then the parts' animation samples and transforms), a zone's animated connections (Zone slot 693
0x8429a0: GetConnectionTransform at the time), the engines (Engine slot 843 0x54ea10: its ramp takes the time its caller
hands it), highways (slot 693 0x5fe110), the player (slot 693 0x7099c0: PlayerController poses), the map's behaviours
(UniverseMapBehavior 0xdc3a00, 0xdb8580).

## The frame's display time

D = T + s * dt. T is the drawing thread's game time (the step whose picture the frame is). s is the frame's display
offset (`rdisp_display_offset`: the offset the world's positions are drawn at): -1..0 with the default 'interpolate'
motion (between the last two steps; clamped at 0 it never moved, seen live on 7 Dec), 0..1 with 'extrapolate'. dt is
the game time the last step advanced (0 while paused; SETA's larger steps scale it).

Bounded: T - dt <= D <= T + dt, the times the world's positions are drawn between (counted `clamped`). A frame whose D
would be below the last frame's keeps the last (held, counted `back`; 1 of 16,317 frames in a live run, and the
effects' own reads saw no step back). A thread time a little behind the last step's (under a second) is held the
same way. Only a load or a jump of a second or more starts again, without extrapolation. A stall (no step: a resync
pause, a save) holds s at 1, so the picture rests at T + dt.

## Stage 3: the main thread's draw

X4::RenderPreviousFrame 0xf9ff40 draws the lists slot 10 wrote (the half g_RenderReadIndex 0x6b66280 names after the
flip; slot 10 writes idx ^ 1) on the main thread, after BeginThreadedRenderFrame 0xfa23a0, from FrameTick and from the
midstep's draw (render_midstep). The view shader constants (0x1216770, below it) take the main thread's game time
(TLS+0x300, set to the global time by BeginThreadedRenderFrame's SyncThreadGameTime) as the shader time, and
g_RenderRealDelta 0x6adfb88 (real time since the last BeginThreadedRenderFrame: 0 in a render-only frame) as the
frame's delta; VideoBase::RenderView 0xf874c0 hands that delta on (the upscaler's frame time).

For the length of the draw, the main thread's game time is the display time slot 10 recorded for the half drawn, and
g_RenderRealDelta is the display time's advance since the last draw (game seconds). Both are set at
BeginThreadedRenderFrame's call of SyncThreadGameTime (0xfa2404, TimerBase::SyncThreadGameTime 0x14b8e20), patched
through a stub, and put back after the draw and present. Not FrameTick's own bytes: the midstep and the parked frames
pin those, and a patch of FrameTick's calls stopped the midstep in a live run (reason 241, pin_frametick). Not the
globals either (game time 0x6b60e38, real time 0x6b60e40): those are the simulation's.

## Status

DISPLAY_CLOCK: `mode`, `frames=` slot 10 calls with a time / moved / still / back / clamped, `dt` (the last step's),
`s` (the last offset), `effect=` calls / given the display time, `glow=` calls / given, `main=` draws / given / X4's
delta was 0 / ours was 0 / put back, `sites`.

## Default

Written as off by default until its proofs; on in every session since the 0.26.x line (native_gate_display_clock).
