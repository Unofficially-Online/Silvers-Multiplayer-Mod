//! The stub page: found near the first reader entry so both entries' jumps reach it, then filled with int3 and
//! both stubs, made executable and flushed (C: pdec_alloc_page and the page part of pdec_arm).
use x4::patch::{CodePage, alloc_near};

use super::jump_bytes::{entry_at, stub_bytes};
use super::state::STATE;
use super::types::{COUNT, PAGE, REACH_HIGH, REACH_LOW, STUB};

/// A page at `page` lies well within a rel32 of the first entry's start.
fn page_fits(page: *mut u8) -> bool {
    let distance = (page as i64).wrapping_sub(entry_at(0).value() as i64);
    distance > REACH_LOW && distance < REACH_HIGH
}

/// A fresh read-write page the entries reach, searched outward from the first entry; NULL when none.
pub fn alloc_page() -> *mut u8 {
    alloc_near(entry_at(0).as_c(), PAGE, page_fits)
}

/// The page (allocated on first use) filled with int3 and both stubs in one write session (read-write, the
/// bytes, execute-read, flush); false: no page or a refused protection change.
pub fn fill() -> bool {
    if STATE.page.get().is_none() {
        STATE.page.set(CodePage::from_c(alloc_page()));
    }
    let Some(page) = STATE.page.get() else {
        return false;
    };
    page.write(|stubs| {
        stubs.fill_int3(0, PAGE as u32) && (0..COUNT).all(|i| stubs.copy((STUB * i) as u32, &stub_bytes(i)))
    })
}
