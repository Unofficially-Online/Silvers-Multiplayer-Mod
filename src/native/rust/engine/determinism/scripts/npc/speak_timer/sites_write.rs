//! A site's word swapped by one 16-bit compare-and-swap (Windows' VirtualProtect, lock cmpxchg, protection back,
//! flush of the two bytes), as C's speak_site_swap; speech_local swaps the mute site through it too.
use x4::{image, patch};

use super::types::TIMER_SITE;

/// `value` in place of `expected` at the 9.00 RVA `at`; whether the site held `expected` (C's speak_site_swap).
pub fn site_write(at: u32, expected: u16, value: u16) -> bool {
    patch::swap_code(image::address(at), expected, value)
}

/// The timer site's swap (C's speak_timer_swap).
pub fn timer_write(expected: u16, value: u16) -> bool {
    site_write(TIMER_SITE, expected, value)
}
