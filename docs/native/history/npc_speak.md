# NPC speak: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_speak.h`.
Newest last.

## 2026-10-27: actual speech selection

SpeakNextLine (U::EntitySpeakData) starts a line: it picks the page and line, starts the voice sound if there is one,
and sets the text duration and the start time. Only speakers started inside a named NPC action, and later lines of the
same speak data and entity pair, enter this bounded trace; playback and timing are untouched. The speaker table ties
each start to the request (`npc_enqueue.h`) that asked for it, so the finish, ready and deadline observers can tell
which request a line belongs to. A reentrant replacement cannot pose as this start: the speaker's request serial must
still match after the call. The request serial is a local lifetime guard, never a seed or an identity.

The NPC RNG hypothesis (`npc_rng.h`) was split off the same day, so this observer never changes a draw.

## 2026-12-02: both X4 builds

The entry maps to the hotfix build through the build table.
