//! The two bytes at the site: X4's jne or our jump (C's cr_site, cr_owned).
use x4::data::cutscene;
use x4::image;

use super::state::STATE;
use super::types::PATCHED;

/// The site's two bytes, 0 when unreadable (C's cr_site).
pub fn site_read() -> u16 {
    image::address_in(STATE.base.get(), cutscene::proposed::site::POST_READY_SITE_10D7A82.rva)
        .read::<u16>()
        .unwrap_or(0)
}

/// True while the site holds our jump, or nothing is patched (C's cr_owned).
pub fn site_owned() -> bool {
    !STATE.patched.is_set() || site_read() == PATCHED
}
