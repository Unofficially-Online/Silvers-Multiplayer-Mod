//! The gate's copy helpers on any thread: whether a range of X4's code overlaps our patches, and X4's own bytes put
//! back into a copy of it (C: scw_overlaps, scw_unpatch_copy).
use x4::image::address;
use x4::{Address, Ordering};

use super::c_api::{ENTRY_RVAS, XFORM_SITE_RVAS};
use super::site_verify::{xform_rel, xform_target};
use super::state::STATE;
use super::types::{ENTRY_BYTES, ORIGINAL, XFORM_SITES};

/// The bytes of a transform call's displacement (after its opcode).
const DISP_BYTES: usize = 4;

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
    if STATE.watch.xform_on.is_set() {
        for rva in XFORM_SITE_RVAS {
            let s = address(rva).value() + 1;
            if a < s + DISP_BYTES && a + bytes > s {
                return true;
            }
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
    if STATE.watch.xform_on.is_set() {
        for (i, rva) in XFORM_SITE_RVAS.iter().enumerate().take(XFORM_SITES) {
            let s = address(*rva).value() + 1;
            let o = xform_rel(i, xform_target()).to_le_bytes();
            for (k, byte) in o.iter().enumerate() {
                if s + k >= a && s + k < a + bytes {
                    copy[s + k - a] = *byte;
                }
            }
        }
    }
}
