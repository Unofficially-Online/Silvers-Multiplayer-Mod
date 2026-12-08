# Builds: history

What was found, and why the code is the way it is. The module: `src/native/engine/x4/builds.h` (was
`lockstep_builds.h`), with the generated `x4/build_table.h`. Newest last.

## 2026-12-02: one gate for two X4 builds
X4's hotfix of 2 Dec (Steam build 27093066, X4 build 634655) relinked the same code with a few functions changed.
Every RVA in the sources stays an X4 9.00 RVA (Steam build 23660954, X4 build 611726). verify() identifies the
running X4.exe by its PE timestamp, image size, file size and full SHA-256 against the table that
tools/dev/x4_build_table.py writes, and sets x4_build; any other executable is refused, as before. At the module's
load x4_select_running picks the build by PE timestamp and image size already, so the features armed before the
gate's start use the right addresses; an unknown executable stays on the 9.00 row, whose pins then refuse every
feature.

For a later build the table holds:
- segments (9.00 start, 9.00 end, delta): .text in a few segments (the same code relinked, a few functions changed),
  and outside .text one row per data object the gate names (a reference decoded from the code of both builds, or a
  vtable matched by its RTTI); x4b1_back holds the same rows sorted by the build's RVA;
- pins: for every SHA-256 pin of the sources whose bytes moved, the build's RVA, the length, the 9.00 hash and the
  build's hash. The tool emits a row only when the range is proven equivalent: the same bytes except references the
  map carries (rel32 calls and jumps, RIP-relative operands, image-relative tables, relocated pointers).

hash_ok compares a pin inside the image against the build's hash of that pin. An RVA the table does not hold maps to
itself and is counted (x4_unmapped, the first in x4_unmapped_first): the gate's status reports it and native tests
assert none. A pin the table does not hold keeps its 9.00 hash and so fails closed. The way back gives X4_NO_RVA for
code the update added, which no table of the gate holds. Struct offsets, vtable slots and TLS offsets are the same in
both builds (the tool compares every instruction; see its report).

## 2026-12-06: memo of the map
On the hotfix every X4P and X4R of every hook and check searched about 2,244 segments (about twelve steps). The
patch-overlap tests of each pin check ask for dozens of addresses, and the per-tick checks cost 1.7 ms of the main
thread's pre-step against 0.65 ms on 9.00; the stack walks' and other hooks' lookups added some more on the
simulation's thread. An address is asked for again and again, and the map never changes. Each answer is now kept in
a direct-mapped 64-bit word: the key (the build and the RVA; an image is below 2^27) in the high half, the mapped RVA
in the low half, written and read as one aligned word (atomic on x64), so two threads that race store answers of the
same map. A key is never 0 (an RVA below 0x1000 is not looked up), so an empty word never answers. An RVA the map
does not hold is not kept: it is looked up and counted every time.

## Code bytes that moved
Byte literals a module compares or copies at a 9.00 RVA are swapped for the build's bytes when they moved
(X4EXPECT; the moved field is a rel32 or RIP-relative operand of the literal, and the row was proven equivalent). A
pin over a module's own copy of image bytes (its patches undone, displacements masked) is looked up by its 9.00 hash
(x4_pin_sha_copy), since the copy is not in the image.
