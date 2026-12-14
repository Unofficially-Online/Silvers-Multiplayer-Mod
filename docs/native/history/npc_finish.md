# NPC finish: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_finish.h`.
Newest last.

## 2026-10-27: completion against the active request

OnSpeakFinished posts SpeakLineFinishedEvent and SpeakFinishedEvent, which wake MD cues. The observer records which
traced speech request started the line that finished, whether it was interrupted, whether audio was enabled, the
speak data's state and the clock. It runs independently of the other observers, under native_gate_npc_diag.

The active start owner differs from a pending replacement request: Speak may finish the old line while it enqueues the
new one, so the callback is never relabelled. The old active line is retired before X4's completion can start another;
the pending ownership stays for later lines of the same request.

The same day the NPC deadline experiment (`npc_deadline.h`, excluded from every session) began to rely on it.
