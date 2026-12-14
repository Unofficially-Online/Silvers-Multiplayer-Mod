# Registry creation contract: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry_creation_contract.h` (before the move `lockstep_registry_creation_contract.h`).

## 2026-10-28: a contract apart from the evidence

The provisional constructor identity (registry creation evidence) and the creation RNG are written in two files that
are included far apart in the gate: the RNG side (creation RNG, included before the evidence) has to name the
evidence's manifest, its attachment snapshot and its error bits. So these live in a small header included early by
the registry's front file. The manifest `REGISTRY_CREATION_1;handle=0000000500000003;policy=observe` is also the
suffix of the agreed preimage: a client whose preimage does not end with it never configures the evidence.

The old top comment said it in one line: a diagnostic identity is not operational readiness, and there is no API that
publishes an actor from it.

## 2026-10-28: the reattachment after a load

The attachment record (configured, mode, acks, phase, closing) was added when the construction ACK2 had to reattach
across X4's own Load lifecycle: the creation RNG reads it to decide whether a second configuration is the same one
after a load or a new one.
