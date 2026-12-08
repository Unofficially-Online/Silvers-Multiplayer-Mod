# NPC deadline: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_deadline.h`.
Newest last.

## 2026-10-27: the NPC deadline experiment

The speech ticker (EntitySpeakData vtable slot 1, 0x563d30) ends a line with a voice sound on the audio-finished path
(state 5) when the audio source reports finished (its state 11, `cmp dword [r10+0x128],0xb` at 0x563e85), that is on
the wall clock of one PC's sound system. The experiment routed only an already finished audio source of an exact
registered NPC request through X4's own deadline check: X4's ticker then owns the change to state 4 and the completion
callback at start + duration. It required the readiness proof (`npc_ready.h`) and the finish observer, and a stub with
ABI and lifecycle guards: the original cmp runs exactly once in the stub.

## 2026-10-29: speech on the game clock for every speaker

In three test runs a ship computer line ended at different ticks on two clients (by tens to hundreds of ms) and woke
different MD cues. native_gate_speech_game_time routes every eligible finished line, of any speaker, through the same
deadline check, so X4 completes it at start + duration on the game clock, with the real audio length the readiness
store wrote to the speak data (+0x18). The speaker's portable key is only recorded. Eligible: state 5, the timer and
interruption flags clear, the audio's length equal to the speak data's duration, a finite positive duration, a finite
start and clock >= start. A flagged line keeps X4's path and is counted (flagged=); anything unreadable or inconsistent
is a failure and stops the gate (reason 120). A client whose audio becomes ready only after the game deadline completes
on the first estimate through X4's state 5; the rows record the duration used.

Both features share the one patch: the experiment installs it with its observers, the speech game time mode without
them. Then the readiness patch, when present, is still put back into the copy for the whole-function pin.

## 2026-11-27: stack walks through the stub

The stub registers its unwind data: in the ticker's frame (jumped to from 0x563e85), after the cmp and its jne, the
flags and rax..r11 pushed, then 0x80 bytes below them.

## Today

The speak timer (`speak_timer.h`) sends every line down the text-timer path, so with both armed no line reaches state 5
and routed= stays 0.
