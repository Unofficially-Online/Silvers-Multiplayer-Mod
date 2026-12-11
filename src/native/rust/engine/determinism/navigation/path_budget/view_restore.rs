//! The gate's patch view: a copy of X4's code that covers the block while it holds ours reads X4's own bytes
//! there, on any thread (C: pbud_overlaps, pbud_unpatch_copy).
use x4::Ordering;
use x4::image::base;

use super::state::STATE;
use super::types::{SIZE, block_at};

/// `bytes` bytes at `source` cover part of the block while the view is on.
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if STATE.any.load(Ordering::SeqCst) == 0 || base().is_null() || source == 0 || bytes == 0 {
        return false;
    }
    let at = block_at().value();
    source < at + SIZE && source.wrapping_add(bytes) > at
}

/// In the `bytes` bytes of `copy` (read from `source`), the part of the block that holds our bytes reads as X4's
/// original; `copy` is not touched when the view does not cover `source`.
pub fn unpatch_copy<'a>(source: usize, bytes: usize, copy: impl FnOnce() -> &'a mut [u8]) {
    if !overlaps(source, bytes) {
        return;
    }
    let at = block_at().value();
    let end = source.wrapping_add(bytes);
    let lo = source.saturating_sub(at);
    let hi = if at + SIZE > end { end - at } else { SIZE };
    let here = at + lo - source;
    let copy = copy();
    let part = &mut copy[here..here + hi - lo];
    if *part == STATE.ours.get()[lo..hi] {
        part.copy_from_slice(&STATE.original.get()[lo..hi]);
    }
}
