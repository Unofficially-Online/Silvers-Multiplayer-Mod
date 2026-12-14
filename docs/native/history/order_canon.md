# Order canon: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/order_canon.h`.
Newest last.

## 2026-10-30: the class of bug

A macro's or ware's address is per process, so an order taken from it differs between clients (the class
loadout_order fixed first, confirmed in a full census). Two more sites read that order directly.

## Generated loadouts

U::Defensible::GenerateLoadout (`0x505fb0`) picks each piece of equipment at 14 calls (`0x5065fe` .. `0x508ed9`)
of one pick function (`0x5012f0`), which walks its candidates' score groups with draws on the thread word and takes
an index into a group. The candidates (`0x28`-byte entries {ware, macro, ...}) come from
U::Container::GetEquipmentWares (`0x4354e0`), whose list is sorted by ware address (at `0x436ab7`, through
`0x4bd9d0`). The same draws can pick another macro. 'canonical' sorts the candidates by macro ID before the call.
Any process could have that order: it only fixes which of the address orders is used.

## Script tables

A table's map compares its keys with one comparator (`0xcca610`). For the types `0xa..0x14`, `0x47..0x52` and others
that is the unsigned value (`0xcca8bf`): the address itself for type `0x47` (a ware) and `0x50` (a macro).
`$table.keys.list`, `.keys.random`, `.random` and the key order that scripts then shuffle and search follow it
(aiscripts trade.find.free, order.trade.middleman, order.mining.routine). 'canonical' detours `0xcca8bf` (E9 to a
stub; the three replaced instructions end at `0xcca8ca`) and compares those two types by ID (the std::string at ware
`+0x10`, macro `+0x20`); every other type, and equal IDs, compare as native. All table operations go through this one
comparator, so the tree stays consistent, and it is fixed before the snapshot load builds any table. 'observe'
compares natively and counts how many comparisons the canonical order would answer differently (less= in the
status).

Rows in the window (ORDER_CANON_ROW): one per pick with at least two candidates, the macros in the order they
arrived, moved=1 when ID order differs. Calls go through one stub (jmp [rip]); pins: the 32 bytes around each call
with the original displacement, and the 11 replaced bytes. Written by compare-and-swap at arm (before the snapshot
load), re-checked by the gate (stop reason 173, next to 172 of loadout_order), restored at the stop. A candidate list
that cannot be ordered stops the gate in 'canonical'.

## The address order census

native_gate_address_order is read only. At arm and once at a given tick, the macro database (`[0x6cf1628]` `+0x40`)
and the ware database (`[0x6cf1620]` `+0x10`), maps of the ID's FNV-1a hash (`+0x20`) to the object (`+0x28`), are
listed in address order: ADDRESS_ORDER_ROW when=arm|tick kind=macro|ware total=N part=K at=(address of the row's
first ID) ids=hash,... `tools/dev/census_address_order.py` compares two clients: how many exist at arm, which
relative orders differ, and whether an object seen at arm and at the tick moved, which says it was rebuilt.

The arm sample is the start menu's: LoadLibraries (`0x9f3610`) runs again for the saved game and clears the macros
(`0xa2d950`), so only the tick sample describes the macros the game plays with. Wares keep their addresses across
that load and their order agreed between clients, which makes the ware half of the comparator harmless but
unneeded; the macro half is what native_gate_macro_arena also gives.

## 2026-10-30: the tick sample

The tick sample is taken from the row drain on the UI thread (the gate tick does not run there, so a thread check
would never pass from it).

## 2026-11-27: stack walks

The comparator stub has an unwind entry (`x4/unwind.h`).

## 2026-12-02: both X4 builds

Addresses map to the hotfix build through the build table.
