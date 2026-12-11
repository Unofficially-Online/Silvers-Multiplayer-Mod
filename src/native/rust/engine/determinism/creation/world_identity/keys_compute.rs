//! Portable keys: the saved ID, else (when world_created armed them) the created ID, each with its class.
use x4::Ordering;

use super::c_api;
use super::ids_record::lookup;
use super::state::{CREATED_GENERATION, PORTABLE_CREATED};
use super::types::{KEY_CREATED, KEY_NONE, KEY_SAVED};

/// The portable keys include created IDs (C's world_key_portable).
pub fn portable() -> bool {
    PORTABLE_CREATED.load(Ordering::SeqCst) != 0
}

/// The portable key of `runtime` and its class: saved, else created, else (0, NONE) (C's world_identity_key).
pub fn key(runtime: u64) -> (u64, u32) {
    let saved = lookup(runtime);
    if saved != 0 {
        return (saved, KEY_SAVED);
    }
    if runtime != 0 && portable() {
        let created = c_api::created_lookup(runtime);
        if created != 0 {
            return (created, KEY_CREATED);
        }
    }
    (0, KEY_NONE)
}

/// The keys' generation for consumers' caches: the created table's, 0 while the portable keys are off (the
/// saved table never changes after the seal) (C's world_identity_generation).
pub fn generation() -> u64 {
    if portable() { CREATED_GENERATION.load(Ordering::SeqCst) as u64 } else { 0 }
}
