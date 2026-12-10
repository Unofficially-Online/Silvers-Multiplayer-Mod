//! The gate's patch view: a copy of X4's code that covers a window holding our jump reads X4's own bytes there,
//! on any thread (C: xrcp_overlaps, xrcp_unpatch_copy).
use x4::image::{address, base, rva900_of};
use x4::{Address, Ordering};

use super::c_api;
use super::state::STATE;
use super::types::{IMAGE_END, WINDOWS};
use super::windows_find::first_ending_after;

/// `bytes` bytes at `source` lie inside X4's image while the view is on.
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if STATE.any.load(Ordering::SeqCst) == 0 || base().is_null() || source == 0 || bytes == 0 {
        return false;
    }
    source < address(IMAGE_END).value() && source.wrapping_add(bytes) > base() as usize
}

/// In the `bytes` bytes of `copy` (read from `source`), every byte of a window holding our jump reads as X4's
/// original; `copy` is not touched when the view does not cover `source`.
pub fn unpatch_copy<'a>(source: usize, bytes: usize, copy: impl FnOnce() -> &'a mut [u8]) {
    if !overlaps(source, bytes) {
        return;
    }
    let lo = rva900_of(Address::new(source));
    let hi = lo.wrapping_add(bytes);
    let copy = copy();
    let mut i = first_ending_after(lo);
    while i < WINDOWS && (c_api::window_rva(i) as usize) < hi {
        if STATE.patched.at(i) != 0 {
            let rva = c_api::window_rva(i) as usize;
            for k in 0..c_api::window_length(i) {
                let at = rva + k;
                if at >= lo && at < hi {
                    copy[at - lo] = STATE.original.at2(i, k);
                }
            }
        }
        i += 1;
    }
}
