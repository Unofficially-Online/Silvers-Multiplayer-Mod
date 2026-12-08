# Speech clock: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/speech_clock.h`. Newest last.

## X4's unpaused clock (9.00)

The unpaused clock is a double at 0x6b60e48 (TimerBase's unpaused real time), guarded by the critical section at
0x6b60e10. FrameTick adds the frame's dt to it unless the game is paused (0xfa3352..0xfa3372).
EntitySpeakData::SpeakNextLine reads it as a line's start (0x561392, stored at +0x20 of the speak data). The 0.05 s
ticker (EntitySpeakData vfunc1, 0x563d30) ends the line once now >= start + duration (the read at 0x5640d4). With
native_gate_speak_timer every line ends on that text deadline.

## Why the clock is set (6 Nov)

In a session every frame adds the same fixed step. But the clock's value at the first gated frame is whatever each
client's boot accumulated: menu and loading frames are not fixed. A deadline that falls on a frame boundary compares
differently at different magnitudes. In a two-client run a mentor's spoken line (NPC_UseCases.OnSpeakFinished) ended
at tick 3748 on one client and at 3750 on the other, though both started it at 3636. Its listeners ran two ticks
apart, so the relay saw mismatches at 3749 and 3750. A rerun reproduced it at the same tick.

The fix sets the clock to one value (65536.0) under X4's lock, once, so every client then adds the same steps. It is
forward only: a clock already past the value (about 18 hours of uptime) refuses. Lines started before the set end at
the first ticker after it, on the same tick everywhere.

Pins: the four instructions that read or write the clock. Their rip-relative displacements name it, so a check of
their opcode and displacement proves the clock's address too. Every gate tick re-checks them, and until the set that
the clock is still below the value; a failure stops the gate with reason 196. Nothing is restored at the stop: the
clock only runs on. The status shows the clock's bits, so clients can be compared tick by tick.

## The set moved to right before tick 1's frame (26 Nov)

Until 26 Nov the set happened at the first gated frame. That was before the boot's loading frames (boot_phase 0..2),
and their number is each client's own: they add their dt too. So one client of every session ran a whole step behind
from tick 1 on (SPEECH_CLOCK at tick 1 showed clock bits 40f000019999999b on one client against 40f0000222222224 on
the last client, in two- and three-client runs). Now the set runs in gate_original_once right before the first step's
frame (issued past completed: tick 1's, or a resumed session's first). Boot, loading and render-only frames run with
issued == completed and are left alone.

## Joining a running session

The clients in the session hold the value plus every frame's addition since tick 0. A joiner at tick T needs that
exact double: the same T additions of the fixed step, in order, from the value. Value + T * step rounds differently.
So the hot join carries the saver's clock at T in its GATE record, and the joiner's admission writes it and marks the
clock set (stage join, join.h join_admit_unpaused). This module then neither sets the start again nor refuses.

## Both X4 builds (2 Dec)

The 2 Dec hotfix build is served by the same gate through the build table; the module's addresses are 9.00 RVAs.
