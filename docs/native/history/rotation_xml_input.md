# Rotation XML input: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/rotation_xml_input.h`
(before the move `rotation_xml_input.h`, same name). Newest last.

## 2026-10-27: read-only helpers over X4's parsed save

X4 keeps a parsed save as nodes: the name id is the 32-bit word at `+12`, and each node has two small vectors, its
children (8-byte node pointers) and its attributes (40-byte records: the name id, then the value as a C++ string at
`+8`). A vector with capacity 4 stores its entries inline in the node; a larger one holds a pointer. The vector fields
sit at other offsets on the two builds: Windows children `+0xc8` / capacity `+0xe8` / count `+0xf0`, attributes
`+0x18` / `+0xb8` / `+0xc0`; Linux `+0xd8` / `+0xf8` / `+0x100` and `+0x20` / `+0xc0` / `+0xc8`. The string is MSVC's
on Windows (length `+16`, capacity `+24`, inline while the capacity is under 16) and libstdc++'s on Linux (pointer,
length `+8`, a 15-character local buffer at `+16`). The layouts are pinned separately; this code is not a build
detector.

Rules of the helpers:
- The caller supplies a guarded byte-copy reader (and a stop test), never a dereference macro. Every address is
  checked for overflow before a read.
- Every read is logged with its address, length and bytes into one bounded snapshot (192 records, 8 KiB), so a replay
  can show later that the same bytes are at the same addresses: a page gone, a node reused or a string altered
  invalidates the capture. The replay is not a synchronization primitive: a wrapper must also exclude X4's Load
  owner before reading and before applying anything.
- Vectors are bounded (at most 32 entries, capacity at most 1024) and the occupied span is validated even when
  entries are read one by one.
- An attribute text must be a plain decimal (optional minus, digits, one point), at most 256 characters, NUL-ended.
- The rotation element (`0x3e7`) has no children; its attributes are pitch `0x32e`, yaw `0x532` and roll `0x3e2`.
  Native selection takes the first match of a name; duplicates are refused in the import mode, and the
  first-attribute mode (the native rule) is for diagnostics only. Any other attribute, and a quaternion child of the
  offset, is refused.
- On failure the caller's snapshot is untouched.

`x4rx_after_original_plan` is pure orchestration for tests over our own memory: the guard, the capture, the
evaluation, then X4's original exactly once even on a refusal, then the guard again, the replay, the nine current
words of the bank (its rotation rows at `+0x10`, rows 16 bytes apart), the replay and the guard once more. It does
not apply the plan and is not a hook wrapper; no lock is held across a callback. A non-returning original cannot
publish a plan. Every candidate word must be a finite binary32 value.

The guard facts (Load serial, owner thread, module, manager) must come from an independently verified Load latch and
manager ownership adapter: a loading flag alone cannot fill them.
