//! The gate's patch view: a copy of X4's code that covers an entry holding our jump reads X4's own five bytes
//! there, on any thread (C: pmath_overlaps, pmath_unpatch_copy).
use x4::Ordering;
use x4::image::address;

use super::bytes_write::{entry_at, patch_bytes};
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES};

/// `bytes` bytes at `source` may cover an entry's five bytes while the view is on.
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if STATE.any.load(Ordering::SeqCst) == 0
        || x4::image::base().is_null()
        || source == 0
        || bytes == 0
        || STATE.page.get().is_null()
    {
        return false;
    }
    let lo = address(STATE.lo.get() as u32).value();
    let hi = address(STATE.hi.get() as u32).value();
    source < hi && source + bytes > lo
}

/// In the `bytes` bytes of `copy` (read from `source`), the parts of each entry that hold our jump read as X4's
/// original bytes; `copy` is not touched when the view does not cover `source`.
pub fn unpatch_copy<'a>(source: usize, bytes: usize, copy: impl FnOnce() -> &'a mut [u8]) {
    if !overlaps(source, bytes) {
        return;
    }
    let copy = copy();
    for i in 0..COUNT {
        let at = entry_at(i).value();
        if at >= source + bytes || at + JUMP_BYTES <= source {
            continue;
        }
        let lo = source.saturating_sub(at);
        let hi = if at + JUMP_BYTES > source + bytes { source + bytes - at } else { JUMP_BYTES };
        let start = at + lo - source;
        let ours = patch_bytes(i);
        if copy[start..start + (hi - lo)] == ours[lo..hi] {
            copy[start..start + (hi - lo)].copy_from_slice(&STATE.original.get()[i][lo..hi]);
        }
    }
}
