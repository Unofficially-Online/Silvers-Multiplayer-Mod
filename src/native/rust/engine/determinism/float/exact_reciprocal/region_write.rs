//! The trampoline region: found near X4's code so every window's jump reaches it, then filled with the emitter's
//! constants and one trampoline per window (C: xrcp_alloc_region, xrcp_build).
use x4::Address;
use x4::image::address;
use x4::patch::{CodePage, alloc_near};

use super::bytes_write::window_at;
use super::c_api;
use super::state::STATE;
use super::types::{PAGE_ANCHOR, REACH_HIGH, REACH_LOW, REGION, WINDOWS};

/// A region at `region` keeps the first and the last window well within a rel32 of it.
fn region_fits(region: *mut u8) -> bool {
    let start = region as i64;
    let far_low = start.wrapping_sub(window_at(0).value() as i64);
    let far_high = (start + REGION as i64).wrapping_sub(window_at(WINDOWS - 1).value() as i64);
    far_low > REACH_LOW && far_low < REACH_HIGH && far_high > REACH_LOW && far_high < REACH_HIGH
}

/// A fresh read-write region every window reaches, searched outward from PAGE_ANCHOR; NULL when none.
fn alloc_region() -> Address {
    Address::new(alloc_near(address(PAGE_ANCHOR).as_c(), REGION, region_fits) as usize)
}

/// The region (allocated on first use) filled with int3, the constants and every trampoline, made executable
/// and flushed; false: no region, a refused protection change, or a refused window (then made executable again).
pub fn build() -> bool {
    if STATE.region.get().is_null() {
        STATE.region.set(alloc_region());
        STATE.region_bytes.set(REGION);
    }
    let Some(page) = CodePage::<REGION>::from_c(STATE.region.get().as_c()) else {
        return false;
    };
    let mut emitted = true;
    let written = page.write(|writer| {
        emitted = writer.fill_int3(0, REGION as u32)
            && writer.copy(0, &c_api::constants())
            && (0..WINDOWS).all(|i| match c_api::emit_window(i, STATE.region.get()) {
                Some(size) => {
                    STATE.sizes.set_at(i, size as u8);
                    true
                }
                None => false,
            });
        emitted
    });
    if !written && !emitted {
        page.write(|_| true); // the emitter refused: executable again (C: VirtualProtect PAGE_EXECUTE_READ)
    }
    written
}
