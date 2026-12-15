//! Show the original bytes of both patched entries when another module checks a pin.
use x4::image::address;
use x4::{Address, Ordering};

use super::c_api::ENTRY_RVAS;
use super::state::STATE;
use super::types::{ENTRY_BYTES, ORIGINAL};

/// `source .. source + bytes` overlaps an entry's seven bytes, or a transform call's displacement while those are
/// ours; false before any install, without the image or for an empty range (C's scw_overlaps).
pub fn overlaps(source: Address, bytes: usize) -> bool {
    if STATE.any.load(Ordering::SeqCst) == 0 || x4::image::base().is_null() || source.is_null() || bytes == 0
    {
        return false;
    }
    let a = source.value();
    for rva in ENTRY_RVAS {
        let lo = address(rva).value();
        if a < lo + ENTRY_BYTES && a + bytes > lo {
            return true;
        }
    }
    false
}

/// X4's own bytes into `copy` (a copy of `source .. source + copy.len()`) where our patches stand (C's
/// scw_unpatch_copy).
pub fn restore_copy(source: Address, copy: &mut [u8]) {
    let bytes = copy.len();
    if !overlaps(source, bytes) {
        return;
    }
    let a = source.value();
    for rva in ENTRY_RVAS {
        let lo = address(rva).value();
        for (i, original) in ORIGINAL.iter().enumerate() {
            if lo + i >= a && lo + i < a + bytes {
                copy[lo + i - a] = *original;
            }
        }
    }
}
