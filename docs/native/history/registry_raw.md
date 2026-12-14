# Registry raw: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/registry_raw.h` (before the move `lockstep_registry_raw.h`).

## 2026-10-27: passive motion evidence of a reserved ship

The construction fixture reserves a dynamic ship, then binds it. Before binding, the clients compare what X4 stored
for that ship's motion. The fields are the stored, frame-relative pathing fields, not a sector transform: no
navigation or transform getter is called and no enrollment or preparation function runs.

The identity is checked first (Find gives the object, `object+8` is the runtime ID, the ID has no saved ID, macro and
owner match the reservation, the controller at `+0x200` is a U::NavigationController whose owner `+0x28` is the object,
its agent `+0x40` lies `0xad0` below its state slots `+0x30`, the agent's owner `+0xef0` is the object), and the
object must not be bound to another actor slot. Then the two pathing state selectors
(`g_PathingStateBufferIndex` `0x38f4ee4` and its twin `0x2f4b6f4`) must be 0/1 and different, and the record pair at
the state slots (`0x1a0` bytes each) is read through both indices: six xyz vectors at stride 16 (the SIMD fourth lanes
are left out, to match the world schema; the first four are translation and basis), the two reference runtime IDs at
`+0xb0`, mode bytes at `+0xcc`, the layer byte at `+0x15b`, bank timing at `+0x150` and `+0x159`; plus the parent
and its ID, the attention bytes (`+0x1ec`) and the controller's timing bytes (`+0xc0`, `+0xd0`).

Everything is read twice, the identity and selectors checked again after, and the two captures must be byte-equal and
the tick unchanged. Two sequential captures detect changed fields; they are not a native atomic snapshot or a
generation lease. The row carries the motion and timing bodies byte for byte as the world nav rows have them, plus an
independently comparable raw pose subset; it is never converted to a UI position.

## 2026-12-02: one gate for both X4 builds

The controller vtable and the two selectors go through the build table (`X4P`).
