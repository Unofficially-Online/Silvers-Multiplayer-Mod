# Spawn RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/spawn_rng.h`. Newest last.

## 29 Oct: load-spawned ships equipped differently

With the load's created objects counted (native_gate_created_load), about 20 ships the load creates had the same
macros on both clients but different equipment (engines, shields, turret types). They are job ships: the job spawn
`0xf06650` (U::JobSpawnSource) calls U::ShipGenerator::Generate `0xc841b0` with the job's own generator state as its
7th argument (job `+0x528` -> state; JobDB seeds it at import as FNV-1a of the job ID xor the session seed, `0xef8fe7`),
and so do god spawns (GodShipEntry::SpawnShip, entry `+0x170+8`) and MD/AI create_ship (the EvaluateSeedAttribute
result). Generate hands that pointer to the macro choice and to InitializeShip `0xc82060`, but InitializeShip's loadout
generator `0x50e4a0` (both call sites and the tail of `0xc7e740`) draws from the calling thread's TLS word (TLS `+0x318`:
Random::FloatState and inline PCG steps). During the load that word comes from Random::SeedThreadState (the clock and
the thread ID), so every load-spawned ship got its own equipment per client; after the seal it is the natural or the
script-keyed simulation word.

## The fix

With 'key' each Generate call whose explicit state pointer is readable runs with the calling thread's word set to a
seed of the state: the loadout then follows the same deterministic input as the macro choice. The caller's word is
restored afterwards (also on unwinding), so draws outside Generate are untouched. 'observe' derives the same key
without writing. Hook: Generate's entry word (a 5-byte jump into thunk slot 3072, shared with the creation trace,
which refuses while this is installed and vice versa). Pins: Generate, InitializeShip and the loadout generator. It
is armed before the load, so the load's job spawns are covered; a loading-UI reload that reruns the configuration
with the same mode is accepted.

## 30 Oct

The Linux gate keys ship loadouts the same way with its own entry, hook and arming.

## 5 Nov

Each row carries the Generate call site (its return RVA) and the image frames above it, to tell job, god and script
spawns apart.

## 7 Dec

The job a generator state belongs to (its ID's FNV-1a hash) is printed in the rows, from the join module's job table.
