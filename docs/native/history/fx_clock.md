# Fx clock: history

Why the fx clock diagnostic was made, what it measured, and what came of it. The module:
`src/native/engine/diagnostics/watches/fx_clock.h`. Newest last.

## Why (7 Dec 2026)

The long-range scan's ring stuttered more after the drawn frame rate went up. In lockstep the game time moves once a
step (20-30 a second) while slot 10 draws 60-100 frames a second: the step frame, the midstep and the render-only
frames. The render-only frames run FrameTick with dt 0, so X4's game, real and unpaused time all stand still between
two steps. Object positions are drawn at the frame's display offset (presentation/render/render_display.h), but
whatever X4 animates from a clock would still advance once a step. The diagnostic measured that per drawn frame.

## What a row measures

Per drawn frame, at the slot 10 wrapper's entry on the MoveWorker (the clocks the render's readers then see):
- `t=`: the drawing thread's game time (TLS `+0x300`): moved, still or back against the frame before, also by kind.
- `real=`: X4's real time (`0x6b60e40`): moved or still.
- `rdelta=`: the main thread's render delta (`g_RenderRealDelta 0x6adfb88`, set by BeginThreadedRenderFrame `0xfa23a0`:
  real time since its last render; VideoBase::RenderView's frame time and the shader constants of `0x1216770` use it).
- `fx=`, `age=`, `phase=`: every `U::EffectObject` (vtable `0x2c39778`) in the camera zone's tree in the drawn bank,
  three levels deep, at most 8192 components a frame. Its age is thread time minus its start `+0x268`, as slot 862
  (`0xd7a230`) and slot 693 compute it. Its phase is X4's own fade factor (slot 862 called with 1.0: fade-in over
  `+0x270` from the start, fade-out over `+0x274` before the end `+0x260`), counted only while fading.
- `pulse=`: the same for effects a long-range scan spawned: an effect whose start equals the game time of one of the
  last 8 scan sends. The scan's spawn (`0x731bc0`) hands SpawnEffect the thread's game time, which is the step's.
- `walk=`, `creators=`: the walk's counts and the most `U::EffectObjectCreator` (`0x2c3b3c0`) in a frame.

A first live test found no effect among the zone's own children, hence the three-level walk.

## Inside the draw call (7 Dec 2026)

`U::EffectObject` slot 693 (`0xd79d40`, the effect's draw: it shows the effect from its start on, scaled by its fade,
both at the thread's game time) was swapped for a counter that reads, at each call in slot 10 on the MoveWorker, what
the readers see there and passes the call on unchanged: `seen=`, `e693=`, `f693=`, `p693=`. The slot is pinned and put
back when the last user lets go.

## What came of it (7 Dec 2026)

In the midstep and render-only frames every X4 clock stood still, 40-51% of the drawn frames in two test runs, so
effects, fades and scan pulses advanced at the step rate. The fix is the display clock
(presentation/render/display_clock.h, `native_gate_display_clock`): for one call of a named draw the thread's game time
becomes the frame's display time and is put back after. It uses the same slot 693 wrapper, which is why the slot has
users. It became a session default the same day.
