//! Swarm seed: swarm missiles fly the same formation on every client. X4 seeds a swarm member's offset with the
//! formation object's address; one byte of X4's code (a REX prefix) makes the seed depend on the member's index
//! only. On in every session (Windows gate): native_gate_swarm_seed = true. The one-byte interlocked write stays C
//! (c_kept.h). C: determinism/random/swarm_seed.h; card: RESHAPE/inventory/port/cards/determinism-random-swarm_seed.md.
pub mod c_api;
mod lua_export;
mod session_arm;
mod state;
mod status_write;
mod types;
