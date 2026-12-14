# NPC enqueue: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_enqueue.h`.
Newest last.

## 2026-10-27: requests bound to their lines

A speech request is resolved once (its lines, priority, recipients), and the lines are spoken later by SpeakNextLine,
possibly synchronously inside the request. The observer registers the request on the speaker before it calls the
original, because Speak can start a line at once as well as queue work. It preserves every argument and the bool
result, and never evaluates an expression again.

When the speech action did not come from a traced NPC action, a known speaker's pending ownership is cleared before
the call: another MD module or native caller may use it now. A rejected request restores the previous owner.

## 2026-11-15: the speaker of a player's own lines

The entry also notes its speaker for the speech-local module (`presentation/ui/speech_local.h`), so a mission call's
lines are its owner's. speech_local's own hook of this entry is not installed while this one is, so this one calls its
note.

## 2026-12-02: both X4 builds

The entry maps to the hotfix build through the build table.
