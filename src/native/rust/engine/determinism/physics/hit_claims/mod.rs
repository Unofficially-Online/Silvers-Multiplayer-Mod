//! Hit claims: the rules that decide hits on players' ships as lockstep inputs, and the input blob's container.
//! A slot ship's owner proposes hits as claims in its per-tick input; every client admits the same claims, checks
//! them against the simulated state in integer geometry and applies them in the same order. No X4 access: the
//! world is behind the callbacks of `HitWorld`. Used by hit_native (on in every session) and the input adapter.
//! Limits: 8 claims per blob, 64 staged per tick, 4096 consumed projectile keys.
//! History: docs/native/history/hit_claims.md
mod claims_encode;
mod claims_resolve;
mod claims_stage;
mod hits_measure;
mod sections_encode;
mod state;
mod types;

// The C names while C code still reads the module (RESHAPE\PORT.md 3.2).
pub mod c_api;

pub use claims_encode::{claim_decode, claim_encode, payload_decode, payload_encode, projectile_key};
pub use claims_resolve::{claims_resolve, defer_ticks, reset};
pub use claims_stage::{stage, was_consumed};
pub use hits_measure::{norm1, within, world_point};
pub use sections_encode::{Decoded, mux_decode, mux_encode};
pub use state::{RESULT_NAMES, STATE};
pub use types::*;
