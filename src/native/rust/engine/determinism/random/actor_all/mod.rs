//! Actor all: every ship with a portable ID draws from its own keyed word, not the thread's.
//! Two umbrella scopes key a ship's Move (tick, ID, ordinal) and its pathing update (tick, ID, dt, time); steering,
//! navigation upkeep and weapon Move have fallbacks with their own domains. Each thread tallies into its own shard,
//! folded at every gate boundary into sums two clients compare. On in every session: native_gate_actor_rng_all.
//! Limits: needs the agent and ship RNG modules and the world identities.
//! History: docs/native/history/actor_all.md
pub mod c_api;
mod frames_count;
mod identity_find;
mod lua_export;
mod ordinals_count;
mod scope_set;
mod session_arm;
mod state;
mod status_write;
mod steps_count;
mod tallies_count;
mod types;
mod updates_set;

pub use frames_count::{armed, frame_count};
pub use state::STATE;
pub use steps_count::steps_count;
