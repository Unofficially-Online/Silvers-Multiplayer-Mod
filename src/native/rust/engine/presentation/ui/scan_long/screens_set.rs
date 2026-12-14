//! What the screen shows of a charge: client k's presentation scope makes the canonical player show slot k's
//! charge at the drawn frame's time, and slot 1's ring on client 1 shows the power by the display clock for
//! one slot 10 call. The bytes come back in screens_restore.
#![allow(clippy::neg_cmp_op_on_partial_ord)] // C's `!(x > y)` keeps a NaN on the refusing side
use core::sync::atomic::Ordering;

use x4::Address;
use x4::data::player;

use super::c_api;
use super::charge_compute::{delay, display_now, duration_global, power_at, start_global};
use super::rings_count::ring_count;
use super::state::STATE;
use super::types::{FULL_SECONDS, NO_START, NO_START_ABOVE, PLAYER_SLOTS};

/// Client k's presentation scope opened at the frame's game time `now`: the canonical player `p1` shows slot
/// `k`'s charge until the scope's leave (C: scl_present_enter).
pub fn present_enter(p1: Address, k: u32, now: f64) {
    if !c_api::armed()
        || STATE.saved.open.get() != 0
        || p1.is_null()
        || !(2..=PLAYER_SLOTS).contains(&k)
        || c_api::base().is_null()
    {
        return;
    }
    let step = now;
    let now = display_now(now);
    let slot = STATE.slots.at((k - 1) as usize);
    STATE.saved.charging.set(p1.offset(player::LRS_CHARGING).load_plain::<u8>());
    STATE.saved.power.set(p1.offset(player::SCAN_PROGRESS).load_plain::<f32>());
    STATE.saved.start.set(start_global().load_plain::<f64>());
    STATE.saved.duration.set(duration_global().load_plain::<f32>());
    STATE.saved.open.set(1);
    let mut power = 0.0f32;
    let mut start = NO_START;
    if slot.charging != 0 && slot.start > NO_START_ABOVE {
        // what a release now would decide
        let (decided, lost) = power_at(now - slot.start, slot.duration, FULL_SECONDS + delay());
        power = decided;
        if !lost {
            start = slot.start;
        }
        if c_api::rendering_in_slot() {
            let (stepped, _) = power_at(step - slot.start, slot.duration, FULL_SECONDS + delay());
            ring_count(power, stepped);
        }
    }
    p1.offset(player::LRS_CHARGING).store_plain::<u8>(slot.charging);
    p1.offset(player::SCAN_PROGRESS).store_plain::<f32>(power);
    start_global().store_plain::<f64>(start);
    duration_global().store_plain::<f32>(slot.duration);
    if slot.charging != 0 {
        STATE.saved.presented.fetch_add(1, Ordering::SeqCst);
    }
}

/// Slot 1's ring on client 1 for one slot 10 call: the canonical player's power at the frame's display time;
/// true when written (X4's own value comes back in ring_leave) (C: scl_ring_enter).
pub fn ring_enter() -> bool {
    if !c_api::armed() || c_api::own_slot() != 1 || c_api::base().is_null() {
        return false;
    }
    let slot = STATE.slots.at(0);
    let p1 = c_api::slot_player(1);
    if p1.is_null()
        || slot.charging == 0
        || !(slot.start > NO_START_ABOVE)
        || p1.offset(player::LRS_CHARGING).load_plain::<u8>() == 0
    {
        return false;
    }
    let Some(step) = c_api::frame_time() else {
        return false;
    };
    let window = FULL_SECONDS + delay();
    let (power, lost) = power_at(display_now(step) - slot.start, slot.duration, window);
    if lost {
        return false;
    }
    STATE.saved.ring_power.set(p1.offset(player::SCAN_PROGRESS).load_plain::<f32>());
    p1.offset(player::SCAN_PROGRESS).store_plain::<f32>(power);
    let (stepped, _) = power_at(step - slot.start, slot.duration, window);
    ring_count(power, stepped);
    true
}
