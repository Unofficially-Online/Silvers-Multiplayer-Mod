//! Other modules' pin views of X4's code (C's txf_overlaps, txf_unpatch_copy): where a copy holds our jump, X4's
//! bytes go back in, so their pins hash X4's code, not ours. Any thread.
use x4::{Address, Ordering, image};

use super::c_api;
use super::state::STATE;
use super::types::SITES;

/// `size` bytes at `at` lie in the `bytes` from `source` (in part or whole).
fn touches(source: Address, bytes: usize, at: Address, size: usize) -> bool {
    source.value() < at.value().wrapping_add(size) && source.value().wrapping_add(bytes) > at.value()
}

/// `at` holds `bytes` (C's plain memcmp).
pub fn holds(at: Address, bytes: &[u8]) -> bool {
    bytes.iter().enumerate().all(|(k, &byte)| at.offset(k).load_plain::<u8>() == byte)
}

/// True when the jumps may stand and the `bytes` read from `source` touch a site.
pub fn overlaps(source: Address, bytes: usize) -> bool {
    if STATE.any.load(Ordering::SeqCst) == 0 || image::base().is_null() || source.is_null() || bytes == 0 {
        return false;
    }
    SITES.iter().any(|&(rva, size)| touches(source, bytes, image::address(rva), size))
}

/// X4's bytes in `copy` (the `bytes` read from `source`) wherever the copied part of a site is our jump's.
pub fn unpatch_copy(source: Address, copy: Address, bytes: usize) {
    if !overlaps(source, bytes) {
        return;
    }
    let patched = STATE.patched.get();
    for (i, &(rva, size)) in SITES.iter().enumerate() {
        let at = image::address(rva);
        if !touches(source, bytes, at, size) {
            continue;
        }
        let lo = if at.value() < source.value() { source.value() - at.value() } else { 0 };
        let end = source.value().wrapping_add(bytes);
        let hi = if at.value().wrapping_add(size) > end { end - at.value() } else { size };
        let here = copy.offset(at.value().wrapping_add(lo).wrapping_sub(source.value()));
        if holds(here, &patched[i][lo..hi]) {
            let head = c_api::head(i);
            for (k, &byte) in head[lo..hi].iter().enumerate() {
                here.offset(k).store_plain::<u8>(byte);
            }
        }
    }
}
