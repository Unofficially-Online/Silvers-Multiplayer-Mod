# Find order: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/find_order.h`.
Newest last.

## 2026-10-29: why

In two censuses a faction subgoal's recon evaluation (FactionSubgoal_Recon.Evaluate) ran under the same script key on
both clients but made different numbers of draws (48 against 54; 34/32 and 30/31). In one, the next tick sent a
different ship on recon and motion diverged 60 ticks later. The evaluation calls find_ship_by_true_owner (multiple,
per space of `$FindShipSpaces`) and shuffle_list on the result (ShuffleListAction `0xbe63d0`: Fisher-Yates on the
thread PCG, N-1 draws for N entries), then commandeers the first entries. Same seed, other draw count: some candidate
list had another length; another pick with the same lengths would need another order. In the other census the size
changes went both ways and left every pick equal.

## The native path (X4 9.00)

FindComponentAction (vtable `0x2c0f3c8`; its constructor `0xb87510` maps find_ship 7/8, find_ship_by_true_owner 9,
find_station 10, find_station_by_true_owner 11, ...) Execute (`0xb87a30`) builds a vector {begin, end, cap} of
Component* with `0xc5c3c0`: per space of space= it walks the sub-space index (space `+0xa8`, `0x5c20c0` /
`0x480ab0`) and per zone the owner bucket of zone `+0xb8` (`0x3b9590` -> `0x48c970` -> `0x4a77d0` / `0x49acc0`:
pointer vectors with holes, chained per key). `0xc5f680` filters (distance), then the call at `0xb87ae3` to the
store `0xd2ab50` keeps the whole list (multiple) or one element picked with the thread PCG. Nothing orders
candidates by a portable key: the order is container insertion history, and nothing removes a component seen twice.

## The fix

The store call (its E8 rel32, a 4-byte compare-and-swap inside one cache line) goes through THUNK_JUMP 4080 to
`find_order_assign`. 'sort' rewrites the vector in place: a repeated pointer keeps its first position only;
components with a saved UniverseID (the world identity map) come first in saved-ID order, components created after
the load follow in their native relative order (counted as unmapped: not yet portable). With
native_gate_portable_created a component with a created identity sorts between them, by created ID (counted as
created; it enters the set and native hashes and the ids like a saved ID), so only components without any portable
identity keep their native relative order: the order (class, ID) of `determinism/creation/world_identity.h`.
'observe' computes the same without writing. The wrapper then tail-jumps (musttail) to the store, so the native
return address stays `0xb87ae8`, which the world values observer checks.

Rows (FIND_ORDER_ROW): tick, the enclosing script RNG owner key and name (portable; 0 outside a keyed scope), a
per-(tick, scope) ordinal, raw and duplicate counts, the unmapped count, an order-free hash of the saved IDs, the
hash of the native saved-ID sequence and up to 32 saved IDs in sorted order. Failures (a foreign return address, an
unreadable vector or component, an oversize list, two components with one saved ID) stop the gate with reason 92;
the stop restores the call.

## 2026-10-30: the Linux gate

The Linux gate includes this module with its own addresses, hook, pins and swap (`FIND_ORDER_OWN_PLATFORM`).

## 2026-11-01: the range finds

At session start two mission scripts (GM_BoardShip at tick 1 and GM_SupplyFactory at tick 7) picked their target
cluster from find_cluster_in_range (object= player.entity, maxdistance 2) plus shuffle_list under equal script keys
and draw counts, yet one client tried other clusters first; the two offers' sectors were where the census later
parted. FindSpaceInRangeAction (vtable `0x2c0f660`, find_cluster_in_range `0x750` / find_sector_in_range) Execute
(`0xb8a890`) collects the spaces within the jump range with `0x3bb200` (clusters) or `0x78cc30` (sectors) into a
red-black tree on its stack keyed by the Component* value (insert `0x3135a0` / `0x345700`: unsigned pointer
compare), erases the ones its match conditions refuse, and at `0xb8af09` calls `0xc602e0` (declaration, tree,
exec), whose only store `0xd2ada0` (called from `0xc604d8` only) walks the tree in order: it appends every space (multiple) or takes the
Random::U64(count)-th (single). The result is in address order of the space objects, a per-process property (the
load's allocation interleaving), which keyed draws cannot repair.

The tree (Execute's `rbp-0x79`): `+0x20` first (leftmost) node, `+0x28` count; the in-order walk ends at the tree
object itself; node `+0` parent, `+8` left, `+0x10` right, `+0x20` Component*, `+0x28` int jumps. 'sort' rewrites
the nodes' (Component*, jumps) pairs along the in-order walk into the same saved-ID order (the tree's key order is
broken on purpose: after this call nothing searches it, Execute only frees its node blocks). Hook: the E8 rel32 at
`0xb8af09` through THUNK_JUMP 48 to `find_order_space_assign`, which tail-jumps to `0xc602e0`. Pins: Execute,
`0xc602e0` and `0xd2ada0`, whole. Rows carry site=space (site=component for the first site); the status counts both,
and the range finds apart (space_*).

## 2026-11-08: the Linux gate's second site

The Linux build inlines the store into Execute; its gate hooks the two entries instead.

## 2026-12-02: both X4 builds

Addresses map to the hotfix build through the build table.
