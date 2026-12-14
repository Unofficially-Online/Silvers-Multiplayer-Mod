# Portable state: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/portable_state.h` (was
`lockstep_portable_state.h`). Newest last.

## 2026-10-27: portable fixture v1
The canonical bytes both platforms were to produce for the 12 fixture ships of the battle snapshot: saved component
IDs, fixture slot, macro and owner identifiers, the saved parent, the hull, and two banks of local position and basis
(the movement state's read and write banks) with two saved references each. The encoder uses no native layouts,
process access, pointers, compiler struct padding, floating-point operations or hashing API, so the same source gives
the same bytes on any compiler. Platform adapters must prove every identity and read before calling it.

## 2026-10-29: stopped
See portable_wire.md for why the line stopped. Nothing in a session uses the encoder any more.
