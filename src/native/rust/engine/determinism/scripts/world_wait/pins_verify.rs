//! The X4 code the saved-Wait hook depends on, checked byte for byte before ai_wait_rng installs the entry patch:
//! the load's frame (FrameTick with X4's branch word put back under our fixed-step patch, the loading-mode
//! switches, GameClass::Load, the clock setters), the pin list (C's world_wait_pin_list, kept C: the tests read it)
//! and the Wait's vtable entries. None of the pinned functions is called (C's world_wait_load_pins,
//! world_wait_pins; on the UI thread before the load).
use x4::data::{blocking_action, wait_action};
use x4::{image, mem};

use super::c_api;
use super::entry_swap::entry;
use super::types::{BRANCH_OURS, BRANCH_X4, LOAD_PINS, TICK_BRANCH, TICK_BYTES, TICK_RVA, TICK_SHA};

/// FrameTick holds only our fixed-step branch patch: hashed with X4's word put back, any other word refused;
/// then the rest of the load's frame (C's world_wait_load_pins).
fn load_pins() -> bool {
    let mut tick = [0u8; TICK_BYTES];
    if !image::address(TICK_RVA).read_into(&mut tick) {
        return false;
    }
    if c_api::dt_installed() != 0 {
        let branch = u16::from_le_bytes([tick[TICK_BRANCH], tick[TICK_BRANCH + 1]]);
        if branch != BRANCH_OURS {
            return false;
        }
        tick[TICK_BRANCH..TICK_BRANCH + 2].copy_from_slice(&BRANCH_X4.to_le_bytes());
    }
    mem::hash_ok(&tick, TICK_SHA)
        && LOAD_PINS.iter().all(|pin| mem::hash_ok_at(image::address(pin.rva).as_c(), pin.size, pin.sha))
}

/// Every pin holds: the load's frame, the list in order, then the vtable's Reattach entry is X4's Reattach and
/// its blocking predicate X4's (C's world_wait_pins).
pub fn pins() -> bool {
    if !load_pins() {
        return false;
    }
    for index in 0..c_api::pin_count() {
        let at = image::address(c_api::pin_rva(index)).as_c();
        if !mem::hash_ok_c(mem::image_slice(at, c_api::pin_size(index) as usize), c_api::pin_sha(index)) {
            return false;
        }
    }
    let vtable = image::address(wait_action::global::VTABLE.rva);
    vtable
        .offset(blocking_action::slot::REATTACH.offset())
        .read::<usize>()
        .is_some_and(|slot| slot == entry().value())
        && vtable
            .offset(blocking_action::slot::IS_BLOCKING.offset())
            .read::<usize>()
            .is_some_and(|slot| slot == image::address(blocking_action::rva::IS_BLOCKING).value())
}
