//! Other modules' pin views of X4's code (C's phyc_overlaps, phyc_unpatch_copy): where a copy holds our call, X4's
//! bytes go back in, so their pins hash X4's code, not ours. Any thread.
use x4::{Address, Ordering, image};

use super::c_api;
use super::state::STATE;
use super::types::{SITE_BYTES, SITES};

/// The six bytes at `at` lie in the `bytes` from `source` (in part or whole).
fn touches(source: Address, bytes: usize, at: Address) -> bool {
    source.value() < at.value().wrapping_add(SITE_BYTES) && source.value().wrapping_add(bytes) > at.value()
}

/// `at` holds `bytes` (C's plain memcmp).
pub fn holds(at: Address, bytes: &[u8]) -> bool {
    bytes.iter().enumerate().all(|(k, &byte)| at.offset(k).load_plain::<u8>() == byte)
}

/// The view is on: our calls may stand, and `bytes` bytes from `source` are a real read.
fn view_on(source: Address, bytes: usize) -> bool {
    STATE.any.load(Ordering::SeqCst) != 0 && !image::base().is_null() && !source.is_null() && bytes != 0
}

/// True when our calls may stand and the `bytes` read from `source` touch a site.
pub fn overlaps(source: Address, bytes: usize) -> bool {
    view_on(source, bytes) && (0..SITES).any(|i| touches(source, bytes, image::address(c_api::site_rva(i))))
}

/// X4's bytes in `copy` (the `bytes` read from `source`) wherever the copied part of a site is our call's.
pub fn unpatch_copy(source: Address, copy: Address, bytes: usize) {
    if !view_on(source, bytes) {
        return;
    }
    let patched = STATE.patched.get();
    let original = STATE.original.get();
    for (i, (old, ours)) in original.iter().zip(&patched).enumerate() {
        let at = image::address(c_api::site_rva(i));
        if !touches(source, bytes, at) {
            continue;
        }
        let lo = if at.value() < source.value() { source.value() - at.value() } else { 0 };
        let end = source.value().wrapping_add(bytes);
        let hi = if at.value().wrapping_add(SITE_BYTES) > end { end - at.value() } else { SITE_BYTES };
        let here = copy.offset(at.value().wrapping_add(lo).wrapping_sub(source.value()));
        if holds(here, &ours[lo..hi]) {
            for (k, &byte) in old[lo..hi].iter().enumerate() {
                here.offset(k).store_plain::<u8>(byte);
            }
        }
    }
}
