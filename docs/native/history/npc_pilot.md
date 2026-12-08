# NPC pilot: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/npc/npc_pilot.h`.
Newest last.

## 2026-10-27: one saved pilot's execution

To follow one pilot of the census fixture save whose behaviour differed between clients, every AI interpreter run,
interrupt run range and script event of that pilot's context is recorded: depth and nesting, entry and exit order, a
local context token (never an identity), script before and after, position, event, argument types, flags, range, RNG
words, and the parent owner from X4's current-ExecState global (an AI script or a cue, named). Every field is read
twice and compared, so a change during the run is visible. No actor is enrolled, no Value is decoded, no RNG scope is
opened and no engine function is called. The watched saved ID is fixed in the source (NPC_PILOT_SAVED); the same watch
survives a loading-UI reload.

## 2026-10-27: pinned interrupt origins

Each interrupt run records its caller through the shared, pinned interrupt origin (`interrupt_origin.h`), versioned.
