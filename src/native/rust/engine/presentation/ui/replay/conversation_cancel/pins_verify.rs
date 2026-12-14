//! The pins: the entry's bytes (its hash and first instructions) and every menu-open site a call of the entry.
use x4::image;

use super::c_api;
use super::types::SITES;

/// The opcode of `call rel32`.
const CALL: u8 = 0xe8;
/// The bytes of `call rel32`.
const CALL_BYTES: u32 = 5;
/// The bytes of a rel32.
const REL32_BYTES: u32 = 4;

/// The entry's bytes and every site a call of the entry (cvc_pins).
pub fn verify_pins() -> bool {
    let base = c_api::image_base();
    if base.is_null()
        || c_api::entry_pin_holds() == 0
        || !image::bytes_are_in(base, c_api::entry_rva(), &c_api::head())
    {
        return false;
    }
    for i in 0..SITES {
        let site = c_api::site_rva(i as u32);
        if !image::bytes_are_in(base, site.wrapping_sub(CALL_BYTES), &[CALL]) {
            return false;
        }
        let rel = i32::from_le_bytes(image::bytes_in::<4>(base, site.wrapping_sub(REL32_BYTES)));
        if image::rel(site, rel) != c_api::entry_rva() {
            return false;
        }
    }
    true
}
