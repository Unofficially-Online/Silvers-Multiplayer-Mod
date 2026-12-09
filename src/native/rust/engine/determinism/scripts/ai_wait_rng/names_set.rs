//! Script names by hash for the rows: the first writer of a hash wins; rows keep only the hash.
use super::c_api::mix;
use super::state::STATE;
use super::types::{NAME_BYTES, NAMES};

/// Keep `name` (cut to 63 bytes) under `hash` unless the hash is there or the table is full (C's
/// ai_wait_name_put).
pub fn name_set(hash: u64, name: &[u8]) {
    let first = (mix(hash) & (NAMES as u64 - 1)) as usize;
    for n in 0..NAMES {
        let entry = &STATE.names[(first + n) & (NAMES - 1)];
        if entry.hash.get() == hash {
            return;
        }
        if entry.hash.get() == 0 {
            let length = name.len().min(NAME_BYTES - 1);
            let mut text = entry.name.get();
            text[..length].copy_from_slice(&name[..length]);
            text[length] = 0;
            entry.name.set(text);
            entry.hash.set(hash);
            return;
        }
    }
}
