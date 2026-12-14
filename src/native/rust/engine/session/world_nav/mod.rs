//! World nav: one ship's navigation state, read as a snapshot that held still, for the world census.
//! A ship's pathing state lives in its agent's banks and pending entries, and X4's threads change it. The census
//! reads it twice, keeps it when both reads agree, and packs fixed fields into its preimage bytes.
//! On as part of the census (native_gate_world_hash_schema 'WORLD_IMPORTED_2', on in every session).
//! Limits: two equal reads lock nothing; a change and change back between them is not seen.
//! History: docs/native/history/world_nav.md
mod c_api;
mod links_read;
mod references_resolve;
mod snapshot_encode;
mod snapshot_read;
mod types;

pub use links_read::address_ok;
pub use references_resolve::references_resolve;
pub use snapshot_encode::{UNRESOLVED_REFERENCE, snapshot_encode};
pub use snapshot_read::{cursor, snapshot_capture, snapshot_take};
pub use types::{BANK_BYTES, Links, MOTION_BYTES, PendingState, RAW_BYTES, Resolver, Snapshot, TIMING_BYTES};
