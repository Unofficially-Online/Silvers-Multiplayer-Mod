# World unknown: history

What was found, and why the code is the way it is. Module: `src/native/engine/diagnostics/world_trace/world_unknown.h`
by the tree map (before the move `lockstep_world_unknown.h`); its purpose fits `diagnostics/world_trace/` beside the
world values trace (see the plan). Newest last.

## 2026-10-28: bounded examples of unresolved owners

The world values trace (typed outputs of early script Actions) classifies each Action by its owner: the exec state's
Value must be an AIScriptContext (tag 0x66, vtable `0x2c6a270`), its entity (`context+0x120`) must have a runtime ID
(`entity+8`) and that ID a saved UniverseID. When any step fails the Action is counted as unknown with a reason
(1 the guard read failed, 2 the tag or context, 3 the context type, 4 the entity, 5 the runtime ID, 6 no saved ID,
7 a known owner on a second path). A count alone does not say which objects these are, so the first four Actions of
each reason (28 at most) are copied: the thread, the boot phase, the tick, the current exec state
(`g_CurrentExecState` `0x38f4c60`), the Value's tag (`exec+0x38`) and value (`exec+0x40`), the owner guard read
again, and the queue phase sample.

The examples explain unresolved ownership. They never classify an owner as foreign and never remove anything from the
parent observer's strict unknown count.

## 2026-10-28: copied identity of reason 6

For reason 6 (an owner entity without a saved ID: an object created after the load) the shared reader
(world_unknown_identity) copies the script frame, the owner and up to eight ancestors twice, then the owner guard and
the phase sample are read again: a change between the two reads marks the boundary as unstable. Both copies of the
script frame must still name the guard's context, lifetime, entity and runtime ID.

## 2026-12-02: one gate for both X4 builds

The read of the current exec state goes through the build table (`X4P`), so the same gate reads it on the 9.00 and
the hotfix image.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
