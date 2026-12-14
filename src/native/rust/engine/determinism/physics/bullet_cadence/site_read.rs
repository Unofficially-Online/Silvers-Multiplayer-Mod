//! The two bytes at UpdateFlight's scheduling branch: X4's jne or our jmp, read and swapped (C's
//! bullet_cadence_site, bullet_cadence_swap).
use x4::data::bullet;
use x4::{Address, image, patch};

/// The branch's address in the running image.
fn site_address() -> Address {
    image::address(bullet::proposed::site::UPDATE_FLIGHT_CADENCE_BRANCH_D50414.rva)
}

/// The site's two bytes as a little-endian word, 0 when unreadable (C's bullet_cadence_site).
pub fn site_read() -> u16 {
    site_address().read::<u16>().unwrap_or(0)
}

/// `value` in place of `expected` by one 16-bit compare-and-swap under a 2-byte protection change and flush;
/// whether the site held `expected` (C's bullet_cadence_swap).
pub fn site_swap(expected: u16, value: u16) -> bool {
    patch::swap_code(site_address(), expected, value)
}
