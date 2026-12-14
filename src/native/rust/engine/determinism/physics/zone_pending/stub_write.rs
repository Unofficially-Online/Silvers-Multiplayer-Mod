//! The shared slots page has room for one caller-aware lock stub.
use x4::patch::{self, CodePage};
use x4::{Address, CText};

use super::c_api::{self, PAGE_BYTES};

/// Reserved offset on the slots page, checked by test_near_page.
pub const STUB: u32 = 0x700;

/// Pass the outer return address, skip the sixth byte of the original call and jump to the wrapper.
fn stub_bytes() -> [u8; 32] {
    let mut bytes = [0xcc; 32];
    bytes[..16].copy_from_slice(&[
        0x48, 0x8b, 0x54, 0x24, 0x60, 0x48, 0x83, 0x04, 0x24, 0x01, 0xff, 0x25, 0x08, 0x00, 0x00, 0x00,
    ]);
    bytes[24..].copy_from_slice(&c_api::enter_address().value().to_le_bytes());
    bytes
}

/// Publish the stub only in empty or already identical space, restoring execute access on collision.
pub fn write(page: CodePage<PAGE_BYTES>) -> Result<Address, CText> {
    let mut reason = CText::of(c"page_protect");
    let written = page.write(|writer| {
        let want = stub_bytes();
        if !page.holds(STUB, &[0; 32]) && !page.holds(STUB, &want) {
            let start = page.address_at(0).expect("slots page");
            let _ = patch::protect_code(start, PAGE_BYTES, patch::PAGE_EXECUTE_READ);
            reason = CText::of(c"stub_taken");
            return false;
        }
        writer.copy(STUB, &want)
    });
    if written { Ok(page.address_at(STUB).expect("pending stub")) } else { Err(reason) }
}
