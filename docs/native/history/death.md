# Death: history

What was found, and why the code is the way it is. The modules: `src/native/engine/determinism/random/death.h` (the
listener and its install) and `src/native/engine/determinism/random/death_all.h` (the keyed seed and two row rings),
before the move `lockstep_death.h` and `lockstep_death_all.h`. Newest last.

## 27-28 Oct: the fixture's deaths

KillEvent is delivered after the bullet update. X4's listener (`U::Ship 0x7cd610`) creates the wreck controller and
draws a random linear and angular velocity for it. For the fixture's actors the listener was run on a seed from the
actor, tick and call (domain "DEATH_01"), restored through a native exception unwind as well. The extra-large ship
class got its own slot (registry coverage of extra-large ships).

## 22 Nov: every ship keyed ('all')

The KillEvent listener of every ship class (Windows `U::Ship 0x7cd610` in the S, M, L and XL vtables' slot 8; Linux
`0x12adf40`, slot 9) gives the wreck its drift: `0x7d3bf0` (inlined in the listener on Linux) draws six
Random::FloatState values from the delivering thread's word (TLS slot 0 `+0x318`, Linux `fs:-0x2720`), three for the
angular and three for the linear velocity, in the same order on both executables. That word is the UI thread's, which
the frame's other users (UI queries, effects, sounds) move by different counts on the two executables.

In a mixed Windows and Linux census, the word at the end of the frame differed at ticks 1, 25-35, 51-61 and 75, and at
75 a Kha'ak ship died. Twelve fighters whose move target was that ship (their flight model's target reference) took
their next step at 77 toward a wreck that drifted differently, and their orientations parted by about 1e-4. With 'all'
the listener runs on a word seeded from the gate tick, the dying ship's portable key (saved ID, or created ID with
native_gate_portable_created) and the kill reason, and the caller's word is put back after it: a wreck drifts the same
on every client whatever else drew that frame. A ship without a portable key, or a kill delivered on another thread,
runs as in X4 (counted `unkeyed=`).

The keyed-death rows record each keyed death's tick, key, reason, the listener's time argument and the delivering
thread's game time (TLS `+0x300`) as it enters, the same text on both gates:
`DEATH_ALL_ROW index= tick= key= reason= time= clock=`. They are written by the UI thread only (the keyed path's guard).

The wreck clock rows were added the same day: the wreck controllers were byte-equal on both executables and the
fighters aiming at it stepped at the same time, yet the target point they took from it was one tick of drift apart.
The rows record every call of the wreck's pose function (U::LinearDecelerationController slot 6, Windows
`0xe27580(this, out, time)`; Linux slot 39 `0x14ddcd0(this, out, flag, time)`) in the ticks
`native_gate_wreck_clock_rows = {first, last}`: the time it is asked for, the calling thread's game time (current
`+0x300` and previous `+0x328`) and thread, and the first four image return addresses, the same text on both gates:
`WRECK_CLOCK index= tick= self= time= cur= prev= thread=ui|main|other chain=`.

## 27 Nov: death lines

The listener also notes a slot ship's kill (method and killer, read only) for the chat's death lines
(`players/slots/pilot_death.h`).

## 7 Dec: a death due as the save loads

A save can hold a kill that is due while it loads (`determinism/random/event_rng.h`). Such a death is keyed too, at
tick 0, so it is the same on every client.
