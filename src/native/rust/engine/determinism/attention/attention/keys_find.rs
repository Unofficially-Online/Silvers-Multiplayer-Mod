//! The two open-addressed tables: portable keys seen (insert-only; a full table is a failure) and runtime IDs of
//! objects without a portable key (this client only; capped).
use super::c_api;
use super::state::STATE;
use super::types::{KEYS_MAX, UNMAPPED_MAX};

/// A key's call (attention_all_first_call): Some(true) its first (now in the table), Some(false) seen before, None
/// the table is full (three quarters used, or no free entry on the whole probe).
pub fn first_call(key: u64) -> Option<bool> {
    let objects = &STATE.objects;
    let mut at = (c_api::lockstep_mix(key) & (KEYS_MAX as u64 - 1)) as usize;
    for _ in 0..KEYS_MAX {
        let here = objects.keys.at(at);
        if here == key {
            return Some(false);
        }
        if here == 0 {
            if objects.key_count.get() >= (KEYS_MAX / 4 * 3) as u32 {
                return None;
            }
            objects.keys.set_at(at, key);
            objects.key_count.bump();
            return Some(true);
        }
        at = (at + 1) & (KEYS_MAX - 1);
    }
    None
}

/// Remember a runtime ID without a portable key once (attention_all_note_unmapped); 0 and a full probe of half
/// the table are dropped.
pub fn unmapped_note(runtime: u64) {
    if runtime == 0 {
        return;
    }
    let objects = &STATE.objects;
    let mut at = (c_api::lockstep_mix(runtime) & (UNMAPPED_MAX as u64 - 1)) as usize;
    for _ in 0..UNMAPPED_MAX / 2 {
        let here = objects.unmapped_ids.at(at);
        if here == runtime {
            return;
        }
        if here == 0 {
            objects.unmapped_ids.set_at(at, runtime);
            objects.unmapped_id_count.bump();
            return;
        }
        at = (at + 1) & (UNMAPPED_MAX - 1);
    }
}
