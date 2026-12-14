# Loadout order: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/loadout_order.h`.
Newest last.

## 2026-10-30: what X4 does

U::Container::GetWantedSupplyOrders (`0x429ad0`) keeps no target: every call recomputes what the station should carry
from its macro and modules (ammunition `0x505730`, deployables `0x5046b0`, units `0x503c40`, all with the range
{-1, 0} at `0x31be918`, so no random fill) and subtracts the stock (`+0x510`, a map by macro pointer). Each generator
returns a map keyed by the macro's address, and that address order decides results in two places:
- the division of a module's unit or deployable allowance by the weights truncates, and two loops (`0x502ee0`, loop
  at `0x503349`; `0x504080`, loop at `0x5043ce`) hand out the rest one by one in map order: the macro with the
  lowest address gets it;
- GetWantedSupplyOrders walks the map in that order to build the wanted list and to spend the free capacity, and its
  listener (`0x42b900`) draws an index into that list.

Heap addresses are per process (SMem::Allocate `0x14b7140` goes through a per-thread allocator, TLS `+0x348`), so
two clients with the same save can disagree about which drone macro is lower. The expected case, from static
reading and the rows of a full census: a station holding 76 units wants cargo drone +1, repair drone -1 (the same
total, one unit on the other macro) on its first evaluation since the load, with nothing changed before it; on the
other client the list is empty and the branch at `0x407df0` is not taken. A tick later the listener removed the
repair drone on one client only.

## The fix

'observe' changes nothing and keeps rows in a window: one LOADOUT_ROW per generator return (kind=out: target and
stock and the macro address of up to four macros, in the native map order) and per non-zero rest (kind=remainder:
the rest, its macros in native order with their counts before it, moved=1 when the canonical order would hand it to
other macros). Two clients' rows show the order that differs.

'canonical' fixes the order to the macro ID, a choice any process could have made by chance: the rest loops are
replaced (E9 to a stub, same arithmetic, the nodes in ID order), the generators' result maps are relinked as a chain
in ID order before GetWantedSupplyOrders walks them (they are local, never searched again and freed by their node
chunks), and the same for what feeds them: the ware list of its first pass (sorted by address at `0x429c64`, by
`0x316f60`), the map of existing users that `0x504970` walks (called at `0x505ef8`) and the candidates of its random
pick (`0x5012f0`, called at `0x504e20`). Calls go through stubs (jmp [rip]) at their six sites. Pins: the 32 bytes
around each call with the original displacement, and the whole of each rest loop. Written by compare-and-swap at arm
(before the snapshot load), re-checked every gate tick (stop reason 172, after 170 UI lazy and 171 supply wants),
restored at the stop. An order that cannot be established (more than 64 nodes, a macro without a readable ID) stops
the gate in 'canonical' rather than run on the native order.

The rest loops' stubs are reached by a jump at the start of each loop, with the stack aligned as there:
`0x503349`: map r10, todo ebx, left r11d (read back at `0x5033e4`); `0x5043ce`: map `[rbp+0x57]`, todo and left
r10d (read back at `0x504464`). The loops' volatile registers are not used after them.

## 2026-10-30: the Linux gate

The Linux gate includes the shared part of this module with its own sites, readers and stubs (`LL_OWN_PLATFORM`).

## 2026-11-27: stack walks

The detour stubs have unwind entries (`x4/unwind.h`).

## 2026-12-02: both X4 builds

Addresses map to the hotfix build through the build table.
