# Registry origin scope: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry_origin_scope.h` (before the move `lockstep_registry_origin_scope.h`).

## 2026-10-27: first-entry provenance

The construction fixture needed to know which native call made a reserved ship's first update: an AI script step
(AIDirector::Move), a ranged interrupt, an event interrupt or the radar. Each hook opens a scope on the stack around
X4's original call, linked to the thread's previous scope, and the registry notes up to 16 pending entries in it. The
scope keeps the calling context, the exec state, the program and its begin/end, the thread's TLS record and the
address of its RNG word, so the note can record the RNG word before and after the call.

These scopes are private provenance. They do not change native state, and they never decide whether an observed entry
is safe to enroll.

## 2026-10-27: presence is a snapshot, not a lease

The identity sample taken at the first origin (object, type, owner getter, owner, controller, controller type and
owner, slots, agent, agent owner) is a passive snapshot of reads. PRESENT means only that the listed reads and
relationships matched at that moment; it is never a lifetime lease or an enrollment verdict. The raw type, owner
getter and controller type pointers are kept besides their RVAs for refusal evidence.

## 2026-10-28: unwinding and creation notes

A scope must close on X4's exception unwind too (the hooks' `__finally` calls the abort path). The creation evidence
added its own note indices to the scope: these index separately resident diagnostic storage, never actor slots, and the
scope records the thread that owns them.
