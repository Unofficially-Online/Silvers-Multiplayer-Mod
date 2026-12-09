//! A script name by its hash, for the rows.
use super::c_api::mix;
use super::state::STATE;
use super::types::NAMES;

/// The name table slot holding `hash`; None for hash 0 or a hash not kept (C's ai_wait_name_get).
pub fn name_find(hash: u64) -> Option<usize> {
    if hash == 0 {
        return None;
    }
    let first = (mix(hash) & (NAMES as u64 - 1)) as usize;
    for n in 0..NAMES {
        let index = (first + n) & (NAMES - 1);
        let entry = &STATE.names[index];
        if entry.hash.get() == hash {
            return Some(index);
        }
        if entry.hash.get() == 0 {
            break;
        }
    }
    None
}
