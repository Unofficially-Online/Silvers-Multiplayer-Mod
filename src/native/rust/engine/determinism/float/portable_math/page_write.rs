//! The stub page: found near X4's CRT math so every entry's jump reaches it, then filled with one stub per entry
//! (C: pmath_alloc_page, pmath_write_page).
use x4::Address;
use x4::image::address;
use x4::patch::{CodePage, alloc_near};

use super::bytes_write::{entry_at, stub_bytes};
use super::state::STATE;
use super::types::{COUNT, JUMP_BYTES, PAGE, PAGE_ANCHOR, REACH_MARGIN, STUB};

/// Every entry's jump reaches a page at `page` with room to spare.
fn page_fits(page: *mut u8) -> bool {
    (0..COUNT).all(|i| {
        let d = (page as i64).wrapping_sub(entry_at(i).value() as i64 + JUMP_BYTES as i64);
        !(d <= i64::from(i32::MIN) + REACH_MARGIN || d >= i64::from(i32::MAX) - REACH_MARGIN)
    })
}

/// A fresh read-write page every entry reaches, searched outward from PAGE_ANCHOR; NULL when none.
pub fn alloc_page() -> Address {
    Address::new(alloc_near(address(PAGE_ANCHOR).as_c(), PAGE, page_fits) as usize)
}

/// The page filled with int3 and every entry's stub, made executable and flushed; false when a protection
/// change failed.
pub fn write_page() -> bool {
    STATE.trig.configure();
    CodePage::<PAGE>::from_c(STATE.page.get().as_c()).is_some_and(|page| {
        page.write(|writer| {
            writer.fill_int3(0, PAGE as u32)
                && (0..COUNT).all(|i| writer.copy((i * STUB) as u32, &stub_bytes(i)))
        })
    })
}
