//! The canonical player's bytes and X4's charge globals put back after a presentation scope or a ring call.
use x4::Address;
use x4::data::player;

use super::c_api;
use super::charge_compute::{duration_global, start_global};
use super::state::STATE;

/// Client k's presentation scope closed: every byte the enter changed comes back (C: scl_present_leave).
pub fn present_leave(p1: Address) {
    if STATE.saved.open.get() == 0 {
        return;
    }
    STATE.saved.open.set(0);
    p1.offset(player::LRS_CHARGING).store_plain::<u8>(STATE.saved.charging.get());
    p1.offset(player::SCAN_PROGRESS).store_plain::<f32>(STATE.saved.power.get());
    start_global().store_plain::<f64>(STATE.saved.start.get());
    duration_global().store_plain::<f32>(STATE.saved.duration.get());
}

/// After a ring call that `entered` wrote: slot 1's player gets X4's own power back (C: scl_ring_leave).
pub fn ring_leave(entered: bool) {
    let p1 = if entered { c_api::slot_player(1) } else { Address::NULL };
    if !p1.is_null() {
        p1.offset(player::SCAN_PROGRESS).store_plain::<f32>(STATE.saved.ring_power.get());
    }
}
