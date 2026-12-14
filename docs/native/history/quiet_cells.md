# Quiet cells: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/quiet_cells.h`
(before the move `lockstep_quiet_cells.h`; a part of the region camera by include). Newest last.

## 2026-12-05: the cells X4 would leave as they are

X4's region pass (`0xeea8a0`) calls its generation `0xee7290` for every cell entry of a store on every pass. Before that
function knows whether there is anything to do for the entry, it walks every region of the cluster
(`0xee7410..0xee7897`):
- the region's bounds (vtable byte offset `0x1498`: `0x7694b0`) and its transform (`0x3dde10`, inside a view cache
  registration);
- is the cell's box (centre: cell * 2000 s; half size: 1000 s * 1.7320508) inside the region's bounds: no -> next region;
- a copy of the region's field list (`+0x288`, under the lock `0x3946a30`), and for each field that makes objects
  (vtable `+0xe0`) and whose row of the radii table (by its size, vtable `+0x20`) is of this level s:
  - near = (1000 s + row[+4])^2 > |camera - cell centre|^2 (single floats, `0xee7712..0xee7776`);
  - present = the field is a key of the entry's map (`+0x10`, under the entry's lock `+0x8f0`);
  - far and present: the field leaves the entry (`0xee66a0`); near and missing: the field goes onto the work list;
- an empty work list: the function returns (`0xee78a5` -> `0xee9f99`). Nothing was written but the stack, a heap block
  that is freed again, and the counts of locks and registrations.

In a steady game that is the whole pass: with three players in three sectors with fields, 4.8 of the region thread's
5.6 ms per step went there (a profile of that day), and the gate's join waits for it.

The stub of that call (field_stores' `rc_fs_generate` in the region camera) answers the same question first, with the
same arithmetic on the same values, and does not call X4 for an entry whose every such field has near == present:
- the bounds, transform and field list of each region are read ONCE per pass of a store, through X4's own functions
  (the same calls X4 makes per entry; the simulation is parked during the pass, so they cannot change in between; a
  pass that gives way to a publish reads them again);
- the box test, the row, the near test and the map walk are X4's instructions, operation for operation (SSE
  intrinsics: no compiler arithmetic is relied on);
- any other answer (a field to add, a field to drop) is X4's call, as ever.
So X4 is asked for exactly the entries it would act on, and for those it runs its own code: objects, zones, order and
random state are untouched; a client with it and one without stay bit-identical.

What it relies on, and how that is guarded:
- the code read above: SHA-256 pins of `0xee7368..0xee78af` and of the bounds getter (the region camera's pins, group
  quiet_cells; both X4 builds through the build table);
- 'check' mode: X4 is called for every entry, and an entry the gate called quiet is compared before and after (its zone,
  the size and the keys of its two maps). Any difference counts (bad=), switches the skip off for the session and is an
  ERROR row. quiet= / asked= is the share a skip would save;
- the pass's registration as a view cache reader (region_reader) must be held: X4 registers around its transform call,
  and the gate's one call per region stands for all of X4's.

The layouts it reads: a cell entry's coordinates are its first three int32; its map of fields has its head at `+0x10`
(root at head `+8`; a node: `+8` and `+0x10` the two children as X4's walk `0xee7791..0xee77c3` takes them, the key at
`+0x20`), its size at `+0x38`; a second map at `+0x8a0` (`0xee66a0` erases from both; its size at `+0x28`), the zone at
`+0x8e0`, the lock at `+0x8f0`. The radii table is rows of five floats: the first row whose `[0]` the field's size
reaches (else the last row), its radius `[1]` (`+4`) and its level, an int, at `+0x10`.

Not skipped: an entry with a field near and missing that X4 then leaves without content (a field with nothing to place,
a zone it cannot have yet): X4 repeats that work every pass, and so does this.

## 2026-12-06: the same answers for less

Measured in a two-player battle: the answer itself took 1.3 of the region thread's 1.7 ms per step, 11,255 entries a pass
against 37 regions each. Now a level's regions are chosen once per pass (`qc_level`):
- a region none of whose fields makes objects of the level cannot change an entry's answer;
- nor can a region out of reach of the level's whole window of cells around the camera, for the entries in that window
  (each entry checks that it is in it). The window is (2n+1)^3 entries, n cells each way; one cell more than that is
  allowed for. A region's box is asked in its own axes, where the cube reaches as far as its three axes' parts add up
  to, rounded up, with 100 m to spare.
- An entry whose map is empty (its size) holds no field.
The answer is the same: the test compares it with the walk over every region, and 'check' compares it with X4.
