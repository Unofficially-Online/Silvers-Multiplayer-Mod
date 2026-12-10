//! Build RNG: a build storage's next update is scheduled from a keyed draw, the same on every client. X4 adds a
//! random 0..10 s from the loading thread's random word, which differs per client; the one call is redirected to a
//! draw seeded by the storage's portable key and the game time, and the thread's word is left untouched. On in every
//! session: native_gate_build_rng = true (needs native_gate_world_identities). The near page with its trampoline, the
//! pins and the displacement swap stay C (c_kept.h). C: determinism/random/build_rng.h; card:
//! RESHAPE/inventory/port/cards/determinism-random-build_rng.md.
pub mod c_api;
mod draw_keyed;
mod lua_export;
mod session_arm;
mod site_check;
mod state;
mod status_write;
mod types;
