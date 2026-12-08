# Pick order: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/pick_order.h`.
Newest last.

## 2026-10-30: what X4 does

A selection table is a map from a parsed record (a macro selection, a generator alternative, a drop entry) to its
weight: node {.., key `+0x20`, weight `+0x28`}, header {.., first `+0x20`, size `+0x28`, chunk list `+0x38`, mode
`+0x40`, total `+0x44`}. Four template copies of one function pick from it (9.00 RVAs `0x4759e0`, `0x475b60`,
`0x476cf0`, `0xe5a450`): modes 0-2 return the first key; mode 3 draws an index below the total and walks the map
subtracting weights (a weight of 0 counts as 1); mode 4 does the same and, if the walk runs out, once more as mode 3.
The map is keyed by the record's address, so the walk order, and with it the first key, is heap order.

Reach, by call site (9.00 RVAs):

| Caller | Sites |
|---|---|
| ShipGenerator | `0xc7d3f6`, `0xc8212a` |
| NPCGenerator | `0xc77fc5` |
| station, factory and prop generators | `0x9254c0`, `0x931360` |
| drops | `0x54933c`, `0x549532`, `0x5496ec` |
| collectables | `0x3cc8fd`, `0x3cda4e`, `0x3cf2dd` |
| mass traffic quotas | |

The tables are built by the library imports: LoadLibraries (`0x9f3610`) runs at each module entry, also for a saved
game (`0x9eebab`). What that rebuilds differs: macros yes (`0xa2d950`), wares no, drops clear first in the code
(DropDBClass::Import `0x548400`). Either way the records come from the shared heap.

## What is stable: the node pool

Nodes come from chunks (`0x320850`: {count `+0`, older chunk `+8`, nodes `+0x10`, `0x30` bytes each}), handed out in
ascending order, and the chunk list only grows. A table built once and never erased from therefore holds its entries
in insertion order, which is the order of the XML file: oldest chunk first, ascending, skipping free nodes (parent
0). That order is independent of any address, needs no hook at build time, and holds for tables built before the
gate arms too.

## The fix

Each function's entry goes through a stub (`E9`) to one C implementation of the logic above. It takes the same draws
from the same generator (Random::I32 `0x14ddf70`, or Random::I32State `0x14ddc40` with the state in r9 for
`0x476cf0` and `0xe5a450`) and walks in the order the mode asks for: 'canonical' pool order, 'observe' the map's own
order, as native. Both modes compute both answers. The stub keeps r9, r10, r11 and xmm0-5, which the native functions
leave alone and a caller may rely on.

Rows in the window (PICK_ORDER_ROW), one per pick from a table of two or more: caller, size, mode, total, draw and
the pool position of what each order picks; moved=1 when they differ. A pool position names the same entry on every
client, so two clients' native= columns differing at one tick is the table order differing.

Pins: each function's whole body. Written by compare-and-swap at arm (before the snapshot load), re-checked every
gate tick (stop reason 174, next to 173 of order_canon), restored at the stop. A table whose pool does not account
for its size stops the gate in 'canonical'.

## 2026-11-27: stack walks

The stubs have unwind entries (`x4/unwind.h`), so the gate's stack tests walk past every stub.

## 2026-12-02: both X4 builds

Addresses map to the hotfix build through the build table.
