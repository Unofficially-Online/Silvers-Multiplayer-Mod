# UI cargo: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/ui/replay/ui_cargo.h`.
Newest last.

## 29 Oct 2026: UI queries advanced the simulation

Container cargo and production are evaluated lazily: `Container::Update` (0x41a910, container, now, force) brings the
container up to the given game time once (+0xa18 holds the last time; a second call at the same time returns at
once). It walks the production modules (`ProductionModule::Step` 0x761720: cycle completion and the next cycle's
timing, `Random::FloatRange` on the thread word) and the cargo they move. The station's trade offers are computed
from that state.

Besides simulation callers, ten UI exports call it on whatever the client's UI shows, at the frame's game time, on
the MoveWorker in the UI slot: GetCargo, GetNumCargo, GetMissileCargo, GetNumMissileCargo, GetUnitCargo,
GetNumUnitCargo, AreWaresWithinContainerProductionLimits, Lua `GetStorageData` (the target monitor's storage row, at
every refresh of the current target), Lua `GetProductionModuleData` and PushVentureLogbookInfo. A container a client
looks at was brought up to date at other times on each client, with draws from the UI slot's word: its production
cycles, cargo and trade offers parted. A soak run with the event random keying on still parted at tick 3600 on two
trade seeds; the full configuration did not.

## The fix

The ten calls (`E8` to 0x41a910, all with force 0 and an unused result) go through stubs on a private page
(`mov r9d, site; jmp [rip]`) to `uic_call`. In an admitted frame on the MoveWorker, 'block' returns without the
update (the query then reads the state the simulation last brought the container to), and 'observe' updates
natively. Both count the call per site and keep one row (tick, site, container portable key) per call, so two
clients' rows name the containers one client evaluated alone. Loading frames and other threads stay native.

Pins: 0x41a910 up to +0x70 (the once-per-time check and the time store), and a 32-byte window around each site with
the original displacement. Written by compare-and-swap at arming (before the first admitted frame), checked every
gate tick (stop 153), restored at the stop.

## Since

`native_gate_ui_lazy` (default 'key') keys the lazy cargo, trade offer and unit updates per container, and UI
queries no longer bring containers up. The session defaults list `native_gate_ui_cargo` as excluded: the fix was not
in the stack that was validated, and it was never validated with it.

## Removed (8 Dec 2026)

The module, its Lua methods, switches, tests and tools were removed with the cut of code no game reaches (group 1
of the 8 Dec cut proposal, accepted by the owner). Its stop reason number, if it had one, stays reserved. The code
is in the history before that commit.
