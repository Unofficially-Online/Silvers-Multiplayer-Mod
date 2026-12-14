# Registry origin identity: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry_origin_identity.h` (before the move `lockstep_registry_origin_identity.h`).

## 2026-10-27: passive presence at the first origin

When the registry first notes a pending update of kind AI for a reserved ship, it also samples the object as it is at
that moment, twice: read-only, no native getter, no reference acquisition, no controller initialisation, no transform
query, no registry binding, no RNG write. The fields read, each with its own read bit:
- the object: vtable (`+0`, must be one of the two supported ship classes) and runtime ID (`+8`, must equal the
  pending one);
- the owner: the class's owner getter at vtable `+0x1620` must be U::Object::GetTrueOwner (`0x352b10`, an 8-byte
  body), then the owner field it returns, object `+0x348`;
- the navigation controller at object `+0x200`: its vtable must be U::NavigationController (`0x2c51158`), its owner
  (`+0x28`) the object, then its state slots (`+0x30`) and its agent (`+0x40`); the agent must lie exactly `0xad0`
  below the state slots, and the agent's owner (`+0xef0`) must be the object.
Each part gets a state: unobserved, absent, unreadable, unsupported, partial or present. A pair of samples is stable (1)
when equal, changed (2), or unreadable (3) when any part could not be read.

The functions whose code establishes these fields are pinned whole: GetTrueOwner `0x352b10` (8 bytes), the creation
setter `0x745e00` (711), the NavigationController constructor `0xea4a00` (375) and its create `0xea8cf0` (1332),
CreateAgent `0xeac530` (582) and the pathing Agent constructor `0xe85360` (1368). No default or base-class layout is
inferred when the observed primary vtable differs.

## 2026-12-02: one gate for both X4 builds

The pins go through the build table (`X4P`), so the hotfix image is checked against its own mapped bytes.
