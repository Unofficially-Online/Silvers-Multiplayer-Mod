# World unknown identity: history

What was found, and why the code is the way it is. Newest last.
Module: `src/native/engine/determinism/creation/world_unknown_identity.h` (before the move `lockstep_world_unknown_identity.h`).

## 2026-10-28: a bounded copy, not a lookup

The unknown-owner examples of the world values trace (world_unknown) needed to say which object owned a script Action
when that object has no saved ID. Calling X4 (Find, a getter, a reference acquisition) from inside a running Action
was ruled out, so the reader copies bytes only, through a read callback that fails closed, within a budget of 512 reads
and 16 KB per event. No native call, no reference, no registry insertion, no canonical identity, no RNG access and no
engine write. Two copies are taken; a difference sets CHANGED. Two equal copies are not a lifetime lease: an object
freed and rebuilt with the same bytes between them (ABA) is not detected.

What one copy holds (the `q`/`d` words of the records):
- the script frame: image, node, exec state, frame, the current exec state global (`g_CurrentExecState` `0x38f4c60`
  must equal the exec state), the Value (tag at `exec+0x38` must be 0x66, payload at `exec+0x40`), the context
  (`payload - 0xa8`), its id (`+8`), its vtable (AI::AIScriptContext `0x2c6a270`), its entity (`+0x120`) and the
  entity's runtime ID, the AI script (`context+0xd8`, AI::AIScript `0x2c69030`), its version (`+0x58`) and name (an
  MSVC string at `+0x10`, 1..95 bytes, printable), the program (`exec+0x10`: node pointer list begin and end), the PC
  (`exec+0x18`, 1-based), and that the node at PC is the frame's node, with its vtable and Execute (`+0x18`) in the
  image;
- the owner and each ancestor: the runtime ID at `+8`, the registry entry, the type, the saved ID, the parent at `+0x70`.

## 2026-10-28: checking the registry entry by hand

The runtime ID is checked against g_UniverseIDMap (`0x6cf1500`) without calling Find: index = ID & 0x1ffffff (1-based),
block = index >> 20 (32 block pointers at map `+0x58`), group = (index & 0xfffff) / 3, 32 bytes each, three object
pointers, the 16-bit generations at `+0x18` and the flags at `+0x1c` (bits 16+4*slot: both of the bits 0 and 2 set
for a live slot). The generation must equal ID >> 25, and the slot's pointer must be the object.

## 2026-10-28: the class from MSVC's RTTI and X4's class stub

The type is checked the way MSVC lays it out: the vtable is 8-aligned and spans to slot 573 (`+0x11e8`), the word
before slot 0 points to the complete object locator (signature 1, offsets 0, type descriptor at `+12`, hierarchy at
`+16`, its own RVA at `+20`), whose type descriptor name at `+16` starts `.?A`. Slot 572 (`+0x11e0`) is X4's
class-bitmap function: a 36-byte stub shared by every class, pinned by SHA-256 with its rel32 zeroed; the rel32 at
`+6`, relative to the stub `+10`, gives the class's bitmap of 32 bytes, two bits per class id. The owner must have
Component (22) and Entity (44); an ancestor Component only. The walk ends at a saved ancestor, a null parent, a cycle,
eight hops or an unsupported object.

Encoding for rows is explicit little-endian: native struct padding is never emitted.

## 2026-12-02: one gate for both X4 builds

The two vtable compares go through `x4_rva`, so the reader works on the 9.00 and the hotfix image.
Removed in cut group 4 (8 Dec 2026): the load-time world trace chain, dead in play.
