//! Show the original entry to image readers only where the copy still contains our jump.
use x4::image;

use super::c_api as c;
use super::types::{HOOKS, PATCH};
use super::x4_needs::entry;

/// Return the intersecting sites lazily so an overlap query stops at the first match.
fn intersections(source: usize, bytes: usize) -> impl Iterator<Item = (usize, usize, usize, usize)> {
    let enabled = c::any() != 0 && !image::base().is_null() && source != 0 && bytes != 0;
    let end = source.wrapping_add(bytes);
    (0..if enabled { HOOKS } else { 0 }).filter_map(move |i| {
        let at = entry(i).value();
        if source >= at + PATCH || end <= at {
            return None;
        }
        let lo = source.saturating_sub(at);
        let hi = (end - at).min(PATCH);
        Some((i, at + lo - source, lo, hi))
    })
}

/// Test the source alone without looking at any destination.
pub fn overlaps(source: usize, bytes: usize) -> bool {
    intersections(source, bytes).next().is_some()
}

/// Read only the intersecting portion of the destination, even for a partial entry.
pub fn unpatch(source: usize, bytes: usize, mut part: impl FnMut(usize, usize) -> &'static mut [u8]) {
    for (i, offset, lo, hi) in intersections(source, bytes) {
        let copy = part(offset, hi - lo);
        if *copy == c::patch_bytes(i)[lo..hi] {
            copy.copy_from_slice(&c::prefix(i)[lo..hi]);
        }
    }
}
