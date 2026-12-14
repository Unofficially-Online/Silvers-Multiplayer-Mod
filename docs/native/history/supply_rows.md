# Supply rows: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/census/supply_rows.h`
(native_gate_supply_rows, diagnostic). The supply events one client delivered alone, and how the rows found their
path.

## Supply events on one client (29 Oct 2026)

In two census runs one client alone delivered `U::SupplyWaresAddedEvent` (vtable `0x2ba72f0`) and
`U::SupplyWaresRemovedEvent` (`0x2ba7398`) on stations, first at seven ticks that matched the ticks where that
run's frame word parted, each followed by about three more portable deliveries. A third run had the same 62
deliveries on both clients.

The events are posted at due = the thread's game time by four functions, reached from Container slot 1101
(`0x42c720`), `Container::UpdateTradeOffers` (`0x4079e0`), Container slot 85 (`0x40e810`) and the script actions
ClampTradeAmount and AddOrRemoveSupplies:

| Event | Function | PostEvent call |
|---|---|---|
| added | `0x428970` | `0x428a41` |
| added | `0x428a90` | `0x428c2a` |
| removed | `0x428c80` | `0x428e1c` |
| removed | `0x428e50` | `0x428fda` |

The four `PostEvent` (`0x99a3f0`) calls are redirected through stubs on a private page near the image (`jmp [rip]`
to one entry per site). For each post in an admitted frame a row records the tick, the site, the station's portable
key, the due time (the double's bits in hex), the thread (the UI thread, main, other) and eight return addresses in
the image above the post; then the event is posted natively. The pins are the four functions with the original call
displacements put back. The calls are written by compare-and-swap at arm, re-checked every gate tick (stop 154) and
restored at the stop.

## The answer (29 Oct 2026)

The adds were posted by slot 1106 (`0x42c9c0`) when supply units are added, that is when pending unit arrivals
are applied lazily (Defensible slot 1105 `0x4d8110`). The UI's `Lua::GetUnitStorageData` applies them too, so a
client whose UI looked at a station brought its units up early. The fix keys the lazy cargo, trade offer and unit
updates per container and keeps UI queries from bringing containers up (presentation/ui/replay/ui_lazy.h and
ui_cargo.h, on in every session). The rows stayed as an opt-in diagnostic.

## Stack walks (27 Nov 2026)

The stubs have unwind data, so stack walks from inside a post pass through them (core unwind tests).
