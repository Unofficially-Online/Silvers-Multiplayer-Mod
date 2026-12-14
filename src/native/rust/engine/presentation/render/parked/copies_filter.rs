//! The shared fingerprint copy's view of our byte (C's park_overlaps, park_unpatch_copy): other modules' pins over
//! the branch hash X4's byte, not ours. Any thread.
use x4::{Address, Ordering, image};

use super::branch_set::site;
use super::state::STATE;
use super::types::{JE, JMP};

/// True when the byte is ours and lies in the `bytes` read from `source`.
pub fn overlaps(source: Address, bytes: usize) -> bool {
    if STATE.patched.load(Ordering::SeqCst) == 0 || image::base().is_null() {
        return false;
    }
    let at = site().value();
    at >= source.value() && at < source.value().wrapping_add(bytes)
}

/// X4's je in `copy` (the `bytes` read from `source`) where our jmp was copied.
pub fn unpatch_copy(source: Address, copy: Address, bytes: usize) {
    if !overlaps(source, bytes) {
        return;
    }
    let byte = copy.offset(site().value().wrapping_sub(source.value()));
    if byte.load_plain::<u8>() == JMP {
        byte.store_plain::<u8>(JE);
    }
}
