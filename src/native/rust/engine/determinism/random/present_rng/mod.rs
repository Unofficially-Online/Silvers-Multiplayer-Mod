//! Present RNG: a client's own effects and combat check never draw from the simulation's word. SpawnEffect in
//! an admitted frame outside a client-local scope draws from its call's word (tick, site, owner, ordinal); the
//! combat-music check from a private counter. The near page, the pins, the entry jumps, the arming, the check
//! and SpawnEffect's return-address shim are kept C (c_kept*.h). C: determinism/random/present_rng.h; card
//! RESHAPE/inventory/port/cards/determinism-random-present_rng.md.
mod c_api;
mod combats_apply;
mod effects_apply;
mod ids_count;
mod lua_export;
mod ordinals_count;
mod owners_find;
mod rows_write;
mod state;
mod status_write;
mod types;
mod words_set;
