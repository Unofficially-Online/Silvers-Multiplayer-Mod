# Tick: history

The module: `src/native/engine/core/tick.h` (was `lockstep_tick.h`). See reports/LOCKSTEP-TICK-RATE-20261030.txt.

## The step rate (30 Oct 2026)
native_gate_tick_hz set through gate.tick_rate before the start: every admitted frame advances game and real time by
exactly dt = 1/hz, the bits of the double division, the same on every client. The world runs at real time when a
step costs at most 1/hz, and the display rate equals the step rate (one render per step) unless the render modules
add frames. What depends on the rate takes it from here: the patched dt, the gate's clock checks, the modules'
"one frame ago" deadlines, the pilot throttle ramp and the prediction step. The relay checks the same step. The
gate's built-in default stayed 60; the session defaults set 30 later. Any whole rate from 20 to 60 is allowed: dt is
one division for any integer, and nothing counts on hz dividing 60.

## Pacing
A step cheaper than 1/hz would run the world faster than real time. Each client holds FrameTick until its own
schedule origin + n/hz, after the permit and after its report left, so no other client waits for the sleep. A late
client runs at once and catches up within 250 ms; further behind it re-bases instead of bursting.

## The inputs' phase (3 Dec 2026, relay forwarding)
Each client's origin is its first frame, when the first permit reached it, so a client nearer the relay starts up to
a one-way trip ahead. Under permits the lag covered that; with forwarding the shorter lag did not, and the near
client waited at the gate before nearly every step (at 200 ms: 1,311 late frames in 3,000 steps against 159, and
far more turn jerk). When the next step's inputs were first held after its deadline, the origin now moves once by
the difference plus a 2 ms cushion: the clock takes the inputs' phase and keeps the rate.

## Waits between looks at another thread
Sleep(1) rounded every look at a worker's ready flag up to a whole timer period (up to 15.6 ms), so a pass that
ended just after a look held the step that much longer. Waits now spin briefly, then nap 0.1 ms on a high-resolution
timer (one per thread), then fall back to Sleep(1). The looks, their locks and their order are unchanged.

## SETA
With SETA (seta.h) FrameTick advances game time by dt * speed, so a step's game time is gate_step_dt(); real time
and the step clock stay gate_tick_dt().
