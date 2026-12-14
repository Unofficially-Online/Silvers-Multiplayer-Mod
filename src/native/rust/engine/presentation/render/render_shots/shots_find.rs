//! The Move callback notes pointers. The step sample deduplicates them by an index per generation.
use x4::Address;

use super::c_api;
use super::state::STATE;
use super::types::{HASH, HASH_BITS, NOTES};

/// Multiplicative hash of an aligned object pointer.
fn slot(object: Address) -> usize {
    let key = (object.value() as u64 >> 4).wrapping_mul(0x9e37_79b9_7f4a_7c15);
    (key >> (64 - HASH_BITS)) as usize
}

/// Resolve an object in this generation, stopping at the first empty hash entry.
pub fn lookup(generation: u32, object: Address) -> Option<u32> {
    let mut h = slot(object);
    for _ in 0..HASH {
        let index = STATE.hash[generation as usize].at(h).checked_sub(1)?;
        if c_api::item(generation, index).object.get() == object {
            return Some(index);
        }
        h = (h + 1) & (HASH - 1);
    }
    None
}

/// Publish a one-based item number in the first free entry.
pub fn insert(generation: u32, index: u32) {
    let mut h = slot(c_api::item(generation, index).object.get());
    let hash = &STATE.hash[generation as usize];
    while hash.at(h) != 0 {
        h = (h + 1) & (HASH - 1);
    }
    hash.set_at(h, index + 1);
}

/// Note movement even before activation, but never exceed the fixed note array.
pub fn note(object: Address) {
    if c_api::armed() == 0 || object.is_null() {
        return;
    }
    if c_api::note_count() >= NOTES {
        c_api::bump_notes_capped();
        return;
    }
    c_api::append_note(object);
    c_api::bump_noted();
}
