//! Which rewritten call a return address belongs to.
use x4::image;

use super::types::{CALL_BYTES, SITE_RVAS, SITES};

/// The index of the call whose return address `back` is, SITES when none (C's md_timed_site_of).
pub fn site_find(back: usize) -> usize {
    (0..SITES)
        .find(|&i| back == image::address(SITE_RVAS[i]).value().wrapping_add(CALL_BYTES))
        .unwrap_or(SITES)
}
