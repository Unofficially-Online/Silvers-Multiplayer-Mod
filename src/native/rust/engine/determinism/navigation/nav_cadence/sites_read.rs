//! The four branch sites as they are and as each mode wants them.
use x4::image;

use super::state::STATE;
use super::types::{SITES, mode};

/// The 2-byte value site `i` holds in `armed_mode` (C's nav_cadence_value): far's, every's, else X4's.
pub fn read_value(i: usize, armed_mode: i32) -> u16 {
    let site = STATE.sites.at(i);
    if armed_mode == mode::FAR {
        site.distant
    } else if armed_mode == mode::EVERY {
        site.every
    } else {
        site.original
    }
}

/// The 2 bytes at site `i` now; 0 when unreadable (C's nav_cadence_site).
pub fn read_site(i: usize) -> u16 {
    image::address(STATE.sites.at(i).rva).read::<u16>().unwrap_or(0)
}

/// Every site holds what `armed_mode` wants (C's nav_cadence_sites_are).
pub fn sites_are(armed_mode: i32) -> bool {
    (0..SITES).all(|i| read_site(i) == read_value(i, armed_mode))
}
