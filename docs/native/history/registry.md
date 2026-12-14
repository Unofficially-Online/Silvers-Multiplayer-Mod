# Registry: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry.h` (before the move `lockstep_registry.h`).

## 2026-10-27: slots and identities apart

The battle fixture's ships live in actor slots 1..12 and its dock anchors in 13 and 14; every per-ship module (flight,
agent, nav, shape, weapon, ...) indexes its arrays by that slot. Dynamic ships made during a session (the
construction fixture) needed slots too, without letting a slot number stand for an identity. So storage slots and
deterministic identities are distinct: slots 13/14 remain dock anchors, and dynamic ships have a bounded,
non-recycled reservation range (slots 15..30). A dynamic ship's RNG identity is its handle with bit 63 set, never its
slot.

A reservation is made by a handle agreed between clients: 16 hex digits, the tick in the high 32 bits (it must equal
the reservation tick), a kind byte of at most 2, a non-zero serial, bit 63 clear; plus a macro name and an owner
faction id, both lower-case letters, digits and underscores. Handles must arrive in ascending order; a repeated
reservation must repeat the same tick, macro and owner.

## 2026-10-27: enrollment guarded before native updates

Once a reservation exists the registry starts observing (`registry_observing`): the ship, nav, agent, flight, spline,
AI, attention, shape, radar, Gravidar, weapon, damage, death, mass, velocity, contact and parameter hooks report
every update of an unbound reserved ship, so a bind that comes after X4 already updated the new object is refused
(late update). The observer prototypes and the update kinds live here because those hooks are included long before
the registry's body.

## 2026-10-27/28: evidence parts

The MD boundary observer, the first AI provenance, the origin scopes, the passive presence and the provisional
creation evidence were added as separate files around this one (see the registry parts), each only observing.

## 2026-12-05: a plain read on the pathing threads

The parallel pathing pass asked `registry_is_observing` for every agent on eight threads, each time a locked
compare-exchange on one shared word: a quarter of each pathing thread's agent updates was the gate's own cost. With
native_gate_path_lean (0 off, 1 on, 2 check: the old values computed beside the new and compared, counted as
lean_hint_bad) the flag is read plainly, request admission looks before it locks, and an agent's identity comes from
the pass's key stage instead of a second guarded read. Nothing of the simulation is involved, so it is a client's own
choice. The flag and its counter were placed in this file because the observer test reads them.
