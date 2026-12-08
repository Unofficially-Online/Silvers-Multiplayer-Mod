# Supply wants: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/census/supply_wants.h`
(native_gate_supply_wants, diagnostic). The station that wanted something on one client alone, and what decided it.

## One client restocked (29 Oct 2026)

In a census run, a station's `UpdateTradeOffers` was entered identically on both clients at tick 187 (same trade
rows), but only one client then brought the station's cargo up to date (from `0x407ebe` and `0x407f24`) and posted
its supply-added event. Both calls are inside the branch at `0x407df0` (`cmp [rbp+0x28],0; je 0x408100`): the count
of the list `0x42ae40` fills from `U::Container::GetWantedSupplyOrders` (`0x429ad0`). That list holds the units,
deployables and ammunition the station wants to restock, turned into their resource wares, and it was empty on the
other client. Its inputs are the station's unit and deployable stock (Defensible `0x4d8a20`, `0x4db410`,
`0x4e0840`, `0x4e0ff0`) against its loadout (VerifyLoadout `0x503c40`, GenerateDeployableLoadout `0x5046b0`,
`0x505730`).

The four calls of `0x429ad0` (GetNumSupplyOrderResources at `0x1e836f`, `0x42ae87` in `0x42ae40`, the supply
listener `0x42b900` at `0x42b98a` and `0x42bd9a`) go through stubs that run it natively and then, in an admitted
frame of the window, keep a row: tick, site, the station's portable key, the third and fourth arguments, the number
of wanted orders and up to three of them (ware ID, amount). The stubs are `jmp [rip]` to one entry per site. The
pins are the 32 bytes around each call with the original displacement. The calls are written by compare-and-swap at
arm, re-checked every gate tick (stop 171) and restored at the stop.

X4 stores each list entry masked: ware = the entry's first qword XOR the entry's address; amount = (its low dword
AND 0x7fffffff) XOR the dword at +8. The amount is signed, the target minus the stock, so a surplus is negative
(`0x42af14` skips it, `0x407fec` negates it). The ware ID is the first `std::string` in the ware object that reads
as an identifier.

## The answer (30 Oct 2026)

GetWantedSupplyOrders keeps no target: each call recomputes it from the macro and modules and subtracts the stock.
The generators return maps keyed by the macro's address, and that order decides the results: the rest of a
truncated division goes to the lowest address (`0x503349`, `0x5043ce`), and `0x429ad0` builds the wanted list and
spends free capacity in that order. Addresses differ per process. The fix orders them by macro ID
(determinism/scripts/loadout_order.h, `native_gate_loadout_order = 'canonical'`, on in every session). The same day
the amounts became signed (4294967295 had been -1, a surplus) and rows say `other=1` for a call off the UI thread.
