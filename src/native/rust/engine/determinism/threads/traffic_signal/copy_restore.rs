//! X4's bytes for other modules' pins (core/gate.c's fp_patch_view): a copy of X4's code shows each site as X4
//! had it while it holds our call (C: tsig_overlaps, tsig_unpatch_copy).
use x4::{Ordering, image};

use super::c_api;
use super::state::STATE;
use super::types::{CALL, SITES};

/// Site i's first byte in the running image.
fn site_at(i: usize) -> usize {
    image::address(c_api::site_rva(i)).value()
}

/// The patch view is off (nothing armed, no image, nothing asked).
fn view_off(source: usize, bytes: usize) -> bool {
    STATE.any.load(Ordering::SeqCst) == 0 || image::base().is_null() || source == 0 || bytes == 0
}

/// [source, source+bytes) touches a site's six bytes.
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if view_off(source, bytes) {
        return false;
    }
    (0..SITES).any(|i| {
        let at = site_at(i);
        source < at + CALL && source + bytes > at
    })
}

/// In the copy of [source, source+bytes), every site's bytes that are ours put back to X4's.
pub fn unpatch_copy(source: usize, bytes: usize, copy: impl FnOnce() -> &'static mut [u8]) {
    if view_off(source, bytes) {
        return;
    }
    let copy = copy();
    let (original, patched) = (STATE.original.get(), STATE.patched.get());
    for i in 0..SITES {
        let at = site_at(i);
        if !(source < at + CALL && source + bytes > at) {
            continue;
        }
        let lo = source.saturating_sub(at);
        let hi = if at + CALL > source + bytes { source + bytes - at } else { CALL };
        let c = at + lo - source;
        let part = &mut copy[c..c + (hi - lo)];
        if *part == patched[i][lo..hi] {
            part.copy_from_slice(&original[i][lo..hi]);
        }
    }
}
