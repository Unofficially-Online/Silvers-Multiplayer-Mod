# NPC provenance: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/npc/npc_provenance.h`. Newest last.

## 2026-10-27: cue event and execution provenance

For a traced NPC execution the capture reads its cue's event record (id and four typed arguments), its links (parent
and three others) and up to eight ancestors, its state, pending count, time and block, and the native owner. X4 keeps
the ExecState it is running in one global (g_CurrentExecState, 0x38f4c60), so an execution's owner is that global's
value when our bracket entered. An owner bracketed by us in the same thread gets its verified caller. Event values are
decoded only where the pairing is known: event 0x580 argument 0 of type object (a saved ID through the world identity
map), event 0x637 argument 0 of type cue (a local token of an already seen, still live cue); every other payload stays
opaque, and its bits are never written out. Cue IDs must be unique while their observed pointer is live. Everything is
read twice and compared. Tokens, names, positions and image offsets are observations of this Windows build, never RNG
identities.

## 2026-10-27: one verified AI dispatch

An interpreter run with no caller in the image, owned by an AI context, takes its caller from the AI hook's one-shot
verified dispatch (`ai.h` `ai_origin_consume`).

## 2026-10-27: before admission

An optional predicate owned by the world queue observer allows frames in boot phase 2 before the first step, under its
own configuration and bounds (open admission, UI thread and time bounds, a stable snapshot of X4's flag and clock).
Without it only phase 3 is observed. A denied reentry of the same ExecState never exposes an older eligible frame,
even if a passing read failure clears before the nested call returns. A false answer of `npc_provenance_current_matches`
means coverage we do not bracket, not proof that X4's global has no executing owner.

## 2026-12-02: both X4 builds

Pins and the global map to the hotfix build through the build table.
