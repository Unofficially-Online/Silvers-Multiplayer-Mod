# Navigation upkeep: history

The module: `determinism/navigation/nav.h` (before the move `lockstep_nav.h`). Newest last.

## 2026-10-27: the refresh deadlines drew from the thread's stream
X4's navigation controller update (vtable slot 33) refreshes a ship's flight parameters at a deadline (`+0xd0`) that
it randomizes by distance. The draw came from the thread's shared random state, so the deadlines depended on what
else the thread had drawn before. The wrapper scopes that stream: for a fixture ship, the thread's random state is
set to a value keyed by the tick, the ship and the call number for the duration of the update, then put back, also
when X4 throws (`__finally`).

The first update of each fixture ship sets the deadline to one step before now, so every PC refreshes it in the same
first step instead of at a deadline left over from the save.

## 2026-10-29: every ship
Ships outside the fixture are keyed by their portable ID through the all-ships module (`actor_all_nav_execute`,
native_gate_actor_rng_all). The refresh cadence module (`nav_cadence.h`) hooks in before and after each update.

## 2026-10-30 and 2026-12-03: the step length
"One step before now" uses the gate's step length, which follows the tick rate and, later, the session speed (SETA).

## 2026-12-02: both X4 builds
The slot entry and the update function map through the build table to the hotfix build.
