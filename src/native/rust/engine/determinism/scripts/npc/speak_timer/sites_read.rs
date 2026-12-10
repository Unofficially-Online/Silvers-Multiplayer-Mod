//! The 16-bit words at the three sites, read guarded (0 when the read fails, as C's zeroed local).
use x4::image;

use super::types::{LIPSYNC_SITE, MUTE_SITE, TIMER_SITE};

/// The word at the 9.00 RVA `rva`, or 0 when it cannot be read.
fn word_read(rva: u32) -> u16 {
    image::address(rva).read::<u16>().unwrap_or(0)
}

/// The timer site's word (C's speak_timer_site).
pub fn timer_read() -> u16 {
    word_read(TIMER_SITE)
}

/// The mute site's word (C's speak_mute_site).
pub fn mute_read() -> u16 {
    word_read(MUTE_SITE)
}

/// The lipsync site's word (C's speak_lipsync_site).
pub fn lipsync_read() -> u16 {
    word_read(LIPSYNC_SITE)
}
