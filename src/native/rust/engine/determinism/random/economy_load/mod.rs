//! Economy load: the first economy run a station gets from a save is keyed, the same on every PC. X4 draws it from the
//! loading thread's RNG word, which differs per process; here X4's schedule call at the import runs on a word keyed
//! by the container's saved ID and its last run. On in every session: native_gate_economy_load_rng = true (needs
//! native_gate_world_identities). The near page with its stub, the pins and the displacement swap stay C
//! (c_kept.h). C: determinism/random/economy_load.h; card:
//! RESHAPE/inventory/port/cards/determinism-random-economy_load.md.
pub mod c_api;
mod lua_export;
mod schedule_keyed;
mod session_arm;
mod site_check;
mod state;
mod status_write;
mod types;
