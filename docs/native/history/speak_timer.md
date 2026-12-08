# Speak timer: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/speak_timer.h`.
Newest last.

## How X4 ends a speech line

U::EntitySpeakData::SpeakNextLine (0x561330) starts the line's voice sound and always sets the line's text duration
(+0x18: characters x 0.08 s x the language's factor, plus 0.6 s) from the start time (+0x20, unpaused real time, one
fixed step per frame). Then the line takes one of two ways, at 0x5617c9:
- no sound handle (+0x14 == 0): state 4, and the 0.05 s game-time ticker (vtable slot 1, 0x563d30) ends the line when
  start + duration is reached. The same frame on every client.
- a sound handle: state 3 waits for the audio thread to report the sound's length (which replaces the duration), then
  state 5 ends the line when the sound's own state changes: the audio thread's wall clock on one client.

OnSpeakFinished (0x562590) posts SpeakLineFinishedEvent and SpeakFinishedEvent, so the cues waiting for a line's end
(event_speak_finished) and the next line run on the frame the local audio decided.

## 2026-10-30: lines on their text timer

In a two-client mission run 8 of 9 lines ended on the same frame; one ended two frames apart, and the cue instance it
woke got a runtime ID many allocations apart on the two clients: the relay saw a mismatch, then the words agreed again
with the IDs allocated in between off by one.

The site's jne (`75 72` at 0x5617cd) became two nops: every line takes state 4, also with a sound handle, which only
plays out (a line that ends before its sound does not stop it, as in X4). It is the way a client without a voice sound
takes anyway, so no sound device, voice setting or audio thread decides. All clients need the same language, because
the duration uses its factor. The speech game time mode (`npc_deadline.h`, native_gate_speech_game_time) keeps the
audio's length and only moves the end to the game clock, so it still depends on the audio being ready and finished
before the deadline; with both armed no line reaches state 5 (its routed= stays 0).

Pins: SpeakNextLine, the ticker, OnSpeakFinished and the duration function, without the words the speech modules
replace (the two entries, the deadline and ready words of the ticker). Every gate tick re-checks the site and the pins;
a failure stops the gate (reason 139; 130 until 1 Nov, when the runtime IDs took that number). The stop restores the
site by compare-and-swap.

## 2026-11-10: the mute site

A second site in the same pinned block belongs to speech_local (`presentation/ui/speech_local.h`): whether a line's
voice sound starts at all. At 0x561637 `cmp byte [rsi+0x60], 0` (the speak data's own mute byte), then at 0x56163b a
`je 0x561644` to the sound start, else `mov eax, ebx` and `jmp 0x56179e` (handle 0). The je as two nops: no line
starts a sound on this client. With the timer site patched, a line with and without a handle take the same way, so the
simulation cannot tell. Either value passes the block pin.

## 2026-11-14: re-pointed SpeakNextLine calls

speech_local re-points four calls of SpeakNextLine inside the pinned ranges (for a player's own lines, the target
readout). The first live run with them stopped both clients at the first tick (139, block_changed). While a site holds
exactly its patched bytes, the range is now hashed with the original call there.

## 2026-11-26: the lipsync

U::BodyClass::Move (0x380dd0) starts a speaking character's lipsync animation (U::BodyClass::StartLipsyncAnim
0x37c640, the file `<voice>/<page>/lipsync/<line>`), and when the animation has a length it set the line's duration to
it: at 0x37caeb the speak data (entity +0x378, or its controlled one's), 0x37cafd `comisd xmm7 (0.0),[rax+0x18]`,
0x37cb02 `jnc`, 0x37cb04 `movsd [rax+0x18],xmm6`. A body moves where it is presented, so the store landed where and
when each client's presentation ran it. In a two-client run 18 of 116 lines ended on a lipsync length instead of their
text (for one line 2.833 s by its lipsync, the bits of the float 2833 * 0.001f, instead of 4.2 s by its text), alike
on both clients. In three-client runs they did not agree: a line ended 16 ticks apart on some clients, its use case
asked for the next line 16 ticks apart, and the runtime IDs parted there.

The `jnc` became a `jmp` over the store: the animation still plays, and the line keeps the duration SpeakNextLine gave
it, the text's, on every client. Pinned (0x37cac0..0x37cb20, the site as either value), armed and restored with the
timer site, and checked every gate tick (lipsync_changed).
