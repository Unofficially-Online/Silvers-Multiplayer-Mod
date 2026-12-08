# Ship: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/ship.h`. Newest last.

## 27 Oct: fixture ships

The RNG is scoped around each fixture ship's own Move (`0x7cc810`), including X4's recursive child walk (weapons,
turrets, navigation upkeep). It neither replaces weapons nor replicates movement or damage, and it does not cover
event delivery outside this call. The Move entries of U::ShipSmall (`0x2b813c8`) and U::ShipExtraLarge (`0x2b9af98`),
the two classes of the battle fixture, are swapped by pointer compare-and-swap. A fixture ship's Move draws from
`actor_seed("SHIP_MOV", tick, actor, 0, call)`.

## 28 Oct and 29 Oct

The word is restored through an exception unwinding through X4's Move (`__finally`). Every other ship's Move is keyed
by its portable ID (actor_all, native_gate_actor_rng_all); a ship moved inside another ship's walk continues that
stream (`actor_all_ship_depth`).

## 27 Nov: medium and large ships keyed as well

U::ShipMedium (vtable `0x2b82440`, slot 674 at `0x2b83950`) and U::ShipLarge (`0x2b9bff8`, slot at `0x2b9d508`) hold the
same Move and kept the frame's word: their own draws and those of their child walk took whatever the frame word was
at their turn, and a draw one client made alone earlier in the frame moved them along. Seen in a large observed
battle: a corvette (ter_m_corvette, a ShipMedium) never opened a ship scope; its turret rescheduled its weapon-mode
update at tick 2,312 (`0x4ef380`: `+0x360` = now + 1 + FloatState(word, 0.5)) with 0.45 on client 1 and 0.03 on client
2, the frame word apart at 2,311 and 2,312, and from that its next pick and a shot on client 1 alone at 2,372 (the
split at 2,373).

Now those two entries point at `ship_ml_move` (data only, compare-and-swap of the vtable slots, before the first
tick): a fixture actor's Move runs as X4's, as before; every other one in an admitted frame on the simulation thread
runs in `actor_all_ship_execute`, keyed by (tick, portable ID, the ship's Move ordinal). The gate's site check covers
both entries. Not covered: U::Ship's own entry (an abstract base) and U::ShipExtraSmall (its own Move `0x7e52f0`).
The Linux gate's all-ship scope covers its own classes.
