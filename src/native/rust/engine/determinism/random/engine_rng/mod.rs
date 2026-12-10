//! Engine RNG: a ship's next engine-parameter refresh comes from a keyed draw, the same on every client. X4
//! reschedules the refresh 8 to 10 s ahead with a draw from the calling thread's word, which earlier draws leave
//! per client; the one call is redirected to a draw seeded by (tick, the ship's portable key), at the snapshot load
//! by (0, key). On in every session: native_gate_engine_refresh_rng = true (needs native_gate_world_identities);
//! stop 136. The near page with its trampoline, the pins and the displacement swap stay C (c_kept.h). C:
//! determinism/random/engine_rng.h; card: RESHAPE/inventory/port/cards/determinism-random-engine_rng.md.
pub mod c_api;
mod draw_keyed;
mod lua_export;
mod session_arm;
mod site_check;
mod state;
mod status_write;
mod types;
