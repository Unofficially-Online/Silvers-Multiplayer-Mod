# Registry native: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry_native.h` (before the move `lockstep_registry_native.h`).

## 2026-10-27: enrollment guarded before native updates

A dynamic ship is reserved at tick T by an agreed handle and bound at T or T+1 on the UI thread. Binding attaches the
gate's per-ship hooks (radar registration, engine parameters, steering); if X4 already updated the new object through
any of those paths, the clients' per-ship state would start from different points. So while any reservation is
unbound, every hooked update of an object without a saved ID whose macro matches a reservation (or of a bound dynamic
ship) is kept as pending evidence: runtime ID, tick, kind, thread, MD order. Pending evidence is read-only; a callback
that follows any observed native update of this exact lifetime is refused before initialisation (late update). The
UI thread's own parameter refresh during the bind is not an update of the ship.

The bind checks, each with a named stage for the refusal row: the object from Find, its runtime ID at `+8`, the
macro (U::Macro vtable `0x2ba5430`, name getter in vtable slot 18 must be `0xefb10`, name string at macro `+0x20`), the
owner (vtable slot 708 `+0x1620` must be GetTrueOwner `0x352b10`, the faction at `+0x348`, its id string at `+0x10`),
the navigation controller at `+0x200` (vtable `0x2c51158`, owner `+0x28`, state slots `+0x30`, agent `+0x40` lying
`0xad0` below the slots, agent owner `+0xef0`). Then the thread's view selector must be 1 with a finite game time,
the Gravidar initial pass must finish (wait up to 1000 ms on the Gravidar table `0x6cf1650`), and the ship is
registered with the radar, its engine parameters refreshed through `0xea1e80` on the write-index state slot
(`0x2f4b6f4`, `0x1a0` bytes each), and its steering model (agent `+0xf10`, owner at model `+0x10`) recognised as the
spline model (vtable `SPLINE_ENTRY-0x70`) or the steering flight model (vtable `FLIGHT_ENTRY-0x70`).

## 2026-10-27: the true owner slot

Static inspection corrected two assumptions. The accepted primary vtable belongs to U::ShipSmall (`0x2b7feb8`), not
the generic ship class. The direct true-owner getter is slot 708 (`+0x1620`); slot 706 (`+0x1610`) returns an apparent
owner when present, otherwise the true owner. The guard checks the direct getter with its exact 8-byte pin (an earlier
pin hashed the wrong bytes and was corrected the same day).

Refusals name the failing predicate and carry bounded local evidence: type and getter RVAs, macro and owner name
lengths and text (lower-case letters, digits, underscores; others printed as dots), controller and agent
relationships, and any pending update's tick, kind, AI note, order and thread. RVAs and bounded native names are
diagnostic, never identity, seed or hash inputs, and no type or relationship is accepted from that read. The evidence
is kept after a later boundary refusal too.

## 2026-10-27: extra-large ships

U::ShipExtraLarge (`0x2b99a88`) was added once its separate move and death vtables were covered by the hooks: exact
completed classes with zero-offset Ship/Object bases, shared by the pending observer and enrollment; transient, base or
unknown classes are refused.

## 2026-10-27: first pending AI provenance

For an AI update the first attempt to read the AI context wins even when a field is unsupported: it annotates an
existing pending lifetime and never creates a reservation, registers an actor, changes RNG or calls the original AI
implementation. The entity chain is walked from the context's entity (`+0x120`) through parents (`+0x70`, 16 hops).

## 2026-10-27/28: ordered with the MD boundary and the creation evidence

Each pending update carries the MD order counter, so construction MD events and first updates interleave in one
order. Every selected observation is also passed to the creation evidence before the first-only deduplication; that
additive observer owns no records of this file.

## 2026-12-02: one gate for both X4 builds

Vtables, getters and pins go through the build table (`X4P`).
