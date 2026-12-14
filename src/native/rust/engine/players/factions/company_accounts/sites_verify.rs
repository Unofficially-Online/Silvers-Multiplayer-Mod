//! The three regions hold the running build's bytes (C's memcmp against X4EXPECT) before anything is written.
use x4::data::container;
use x4::image;

use super::c_api;
use super::types::{A_REGION_BYTES, B_REGION_BYTES, C_REGION_BYTES};

/// The owner update, the account hand-over and the surplus hand-over hold X4's bytes, in that order; false without
/// the image (cacc_pins).
pub fn pins() -> bool {
    let base = c_api::pnat_base();
    if base.is_null() {
        return false;
    }
    let mut a = [0u8; A_REGION_BYTES];
    let mut b = [0u8; B_REGION_BYTES];
    let mut c = [0u8; C_REGION_BYTES];
    c_api::region_a_bytes(&mut a);
    c_api::region_b_bytes(&mut b);
    c_api::region_c_bytes(&mut c);
    region_holds(container::proposed::pin::OWNER_UPDATE_PLAYER_OWNER_TEST.rva, &a)
        && region_holds(container::proposed::pin::ACCOUNT_HANDOVER_PLAYER_OWNER_TEST.rva, &b)
        && region_holds(container::proposed::pin::SURPLUS_HANDOVER_PLAYER_OWNER_TEST.rva, &c)
}

/// The image at pnat_base holds the running build's form of these 9.00 bytes at `rva`.
fn region_holds(rva: u32, bytes: &[u8]) -> bool {
    image::bytes_are_in(c_api::pnat_base(), rva, image::expect_bytes(rva, bytes))
}
