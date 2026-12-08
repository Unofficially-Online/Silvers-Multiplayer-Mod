# Input feedback: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/ui/input_feedback.h`. Newest last.

## What X4 does (9.00)

X4 answers an input with feedback on this PC. U::InputFeedbackManager's three entries (actions 0x1257950, states
0x1257a20, held keys 0x1257b00; the manager is [0x6cf1890]) look the input up in this PC's feedback settings: a text
option and a voice option, both 1 or less meaning nothing. They call the worker 0x1257ca0(manager, line, text option,
voice option, data, value). The worker shows the line's text when the manager's state +0x100 is 2 or 4 (text option
2: a ticker message; 3: the HUD's line). When that state is 3 or 4 and the voice option is 2, it asks the universe
player's speaker (0x703ac0 among the player's children: its computer) to speak the line (text page 20234; Speak
0x55c750 -> the request 0x561a10).

## 3 and 4 Dec: other players' notices

Every client replays every slot's inputs, so another player's input showed its ticker and spoke its line on every
client: the container magnet (a "Container Magnet deactivated" notice on a client whose player had not held the key),
docking requests (shown on both players' screens; the dock key's notice 0x71b256 -> 0x1257950), and the cover and
stance keys before cover_slots took them.

## The fix

The worker's entry jumps here; its first instruction runs from a trampoline on this module's page. A call belongs to
the player whose input runs now: inside slot k's scope (pstk_scope_slot) to slot k; in the gate's replay of the step
outside every scope (slot 1's stock record, the UI replay of slot 1, the probe's own calls of stock functions:
pstk_replay_phase, uirep_replaying) to slot 1. Every other call passes as it came: this client's own UI (its menus'
TriggerInputFeedback 0x1bd050: travel mode, SETA, chat, a platform's undock; its presentation scope), and the
simulation outside the replay.
- On the input's own client (or in a slot-less session): X4's worker with its text option as it came.
- On every other client, and on a hot joiner while it catches up: X4's worker with text option 0, so no ticker and no
  HUD line on this screen.

No voice in a session, on any client and for any call (voice option 0). The speaker's queue, its lines and their
timers are simulation state (SpeakFinishedEvent, event_speak_finished cues, the lines' runtime IDs: speak_timer), and
whether X4 speaks a feedback line is this PC's own option (Settings: input feedback off / text / voice / text and
voice, the manager's state 1..4, and each input's own voice option). A client whose player chose voice queued lines
the others did not. The calls whose line X4 would have spoken here are counted (voiced=). In case a line is still
asked for during a call, its speaker is noted for the input's player (spl_input_owner, read by spl_queue_note in
speech_local): heard and subtitled on that player's client alone.

The text part reaches no simulation draw (9.00: no RNG call and no thread word below it). Every call through here
still compares the thread's simulation word before and after (drew=), on every client.

Pinned: the worker's first 0x29 bytes (to `mov r12d,r8d`: the text option), its two text tests (`cmp r12d,2` /
`cmp r12d,3`), its two reads of the manager's state, its voice test (`cmp r9d,2`), and each entry's call of it. On a
mismatch nothing is installed (why=pins) and X4 shows every input on every client as before. The stop restores the
entry by compare-and-swap.
