//! The gate's patch view: a copy of X4's code that covers an entry holding our jump reads X4's own bytes there,
//! on any thread (C: pdec_overlaps, pdec_unpatch_copy).
use x4::Ordering;
use x4::image::base;

use super::jump_bytes::{entry_at, page_address, patch_bytes};
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES};

/// `bytes` bytes at `source` cover part of an entry while the view is on (and a page exists).
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if STATE.any.load(Ordering::SeqCst) == 0
        || base().is_null()
        || source == 0
        || bytes == 0
        || page_address() == 0
    {
        return false;
    }
    (0..COUNT).any(|i| {
        let at = entry_at(i).value();
        source < at + JUMP_BYTES && source.wrapping_add(bytes) > at
    })
}

/// In the `bytes` bytes of `copy` (read from `source`), the part of each entry that holds our jump's bytes reads
/// as X4's original; `copy` is not touched when the view does not cover `source`.
pub fn unpatch_copy<'a>(source: usize, bytes: usize, copy: impl FnOnce() -> &'a mut [u8]) {
    if !overlaps(source, bytes) {
        return;
    }
    let copy = copy();
    let end = source.wrapping_add(bytes);
    for i in 0..COUNT {
        let at = entry_at(i).value();
        if at >= end || at + JUMP_BYTES <= source {
            continue;
        }
        let lo = source.saturating_sub(at);
        let hi = if at + JUMP_BYTES > end { end - at } else { JUMP_BYTES };
        let here = at + lo - source;
        let ours = patch_bytes(i);
        if copy[here..here + hi - lo] == ours[lo..hi] {
            copy[here..here + hi - lo].copy_from_slice(&STATE.original.at(i)[lo..hi]);
        }
    }
}
