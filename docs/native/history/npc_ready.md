# NPC ready: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_ready.h`.
Newest last.

## 2026-10-27: proof of the audio's length

A line with a voice sound waits (state 3) for the audio thread to report the sound's length. The speech ticker
(EntitySpeakData vtable slot 1, 0x563d30) then stores it into the speak data's duration (+0x18). The NPC deadline
experiment routes completions on that duration, so it needs proof that the stored value is the one the audio reported,
for exactly the request it traces. The site is the `movsd [rdi+0x18],xmm1` at 0x563fb7, reached from 0x563fb0. A stub
there calls the observer with the speak data and the double in XMM1 (already the second argument in the Windows ABI),
then does the original store exactly once and jumps back. The observer checks that the line, page and start still
belong to the active request, and that a repeat carries the same value. It only observes.

## 2026-11-27: stack walks through the stub

The stub registers unwind data: in the ticker's frame (jumped to from 0x563fb7), the flags and rax..r11 pushed, then
0x80 bytes below them. A stack walk passes through it.

## 2026-12-02: both X4 builds

The site maps to the hotfix build through the build table.
