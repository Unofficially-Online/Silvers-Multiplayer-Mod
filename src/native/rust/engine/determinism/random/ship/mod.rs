//! Ship: every ship's Move draws from a random word keyed alike on every client. The gate takes the Move slot of
//! the small, medium, large and extra-large ship vtables: a fixture ship's Move and its child walk draw from a seed
//! of (tick, actor, call); every other ship's runs in actor_all's scope, keyed by its portable ID; the caller's word
//! is put back after, also when X4's Move unwinds. On in every session: native_gate_ship_rng,
//! native_gate_actor_rng_ml. The vtable entry's compare-and-swap stays C (c_kept.h). C: determinism/random/ship.h;
//! card: RESHAPE/inventory/port/cards/determinism-random-ship.md.
pub mod c_api;
mod lua_export;
mod moves_apply;
mod slots_install;
mod state;
mod status_write;
mod types;
