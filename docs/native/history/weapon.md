# Weapon: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/physics/weapon.h`. Newest last.

## 27 Oct: fixture guns

U::Weapon::Move (`0x8132d0`, vtable slot 674 of Weapon, Turret, MissileLauncher and MissileTurret) runs a weapon's
frame and draws from the thread's RNG word (TLS block `+0x318`). The gate swaps the slot-674 entry of the Weapon
vtable (`0x2b69788`) and of the MissileLauncher vtable (`0x2b03e98`) for its own Move, each by one pointer
compare-and-swap; X4's own Move still runs exactly once.

Fixture guns are identified by actor and physical upgrade slot, never by the process-local UniverseID order: the
probe registers each gun (`gate.weapon_register`) and the gate checks its vtable, ID and that it hangs under the
actor's ship (walking `+0x70` parents). A registered gun's Move draws from
`actor_seed("WEAPON_M", tick, actor, slot, call)`, and the caller's word is put back afterwards.

The same day the player fire fixture was added: a gun that is not registered is first offered to it
(`player_weapon_observe`). The fixed-tick and combat DLLs patch the same code; with either loaded the hook refuses.

## 28 Oct

The word is restored through an exception unwinding through X4's Move (`__finally`), and a nested walk saves and
restores the current context.

## 29 Oct

Every other portable ship's weapon is keyed by its portable ID (actor_all, native_gate_actor_rng_all).

## 2 Dec

Moved onto the build table (X4P) for the X4 hotfix of 2 Dec.
