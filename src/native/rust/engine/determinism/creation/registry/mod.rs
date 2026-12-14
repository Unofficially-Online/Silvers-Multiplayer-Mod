//! Registry: the gate's actor slots, the observer flag and the lean pathing switch every game reads.
//! Per-ship state everywhere is indexed by actor slot, so a slot's role is one answer for every module; the
//! construction fixture's dynamic ships (slots 15 on, still C: registry_fixture.h) are reached by their handle.
//! Turn on: always; native_gate_path_lean makes the observer check a plain read.
//! Limits: 30 slots; a slot number is storage, not a portable identity.
//! History: docs/native/history/registry.md
pub mod c_api;
mod observing_get;
mod roles_get;
mod state;
mod types;

pub use observing_get::is_observing;
pub use roles_get::{is_dock, is_ship, number_is_ship, rng_identity, role};
pub use state::{ACTOR_COMPONENTS, ACTOR_IDS, LEAN_MODE, OBSERVING, STATE};
pub use types::{ActorRole, LeanMode};
