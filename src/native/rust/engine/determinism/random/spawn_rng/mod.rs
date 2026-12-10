//! Spawn RNG: a ship's loadout follows the generator state its caller passed, not the thread's random word. X4's
//! ship generator picks the macro from the caller's explicit state but the loadout from the thread's word, which the
//! load seeds from the clock; in each Generate call the thread's word is set from the explicit state ('key') and put
//! back after. On in every session: native_gate_spawn_rng = 'key'. The scope is opened and closed by the creation
//! trace's Generate wrapper (determinism/random/creation_trace_forward.h); the pins and the entry-word swap stay C
//! (c_kept.h). C: determinism/random/spawn_rng.h; card: RESHAPE/inventory/port/cards/determinism-random-spawn_rng.md.
pub mod c_api;
mod lua_export;
mod scope_set;
mod session_arm;
mod state;
mod status_write;
mod types;
