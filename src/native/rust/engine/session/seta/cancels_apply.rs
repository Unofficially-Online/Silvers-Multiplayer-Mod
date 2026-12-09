//! Interruptions: a voter's interruption noted for the boundary and its activity ended as X4's cancel ends it;
//! X4's own cancels (game over, the STOP key) run as ever and are noted when they changed the speed.
use x4::{Address, CText, Ordering, data, gate, image};

use super::c_api;
use super::c_api::PILOT_SLOTS;
use super::state::STATE;
use super::{fail, slots_find};

/// Notes slot k's interruption for the next boundary: its bit, the last slot, reason and tick (seta_note).
pub fn note(k: u32, reason: i32) {
    if k == 0 || k > PILOT_SLOTS {
        return;
    }
    STATE.cancel_mask.fetch_or((1u32 << (k - 1)) as i32, Ordering::SeqCst);
    STATE.last_slot.swap(k as i32, Ordering::SeqCst);
    STATE.last_reason.swap(reason, Ordering::SeqCst);
    STATE.last_tick.swap(gate::tick() as i64, Ordering::SeqCst);
    STATE.calls.interrupts.fetch_add(1, Ordering::SeqCst);
}

/// Ends slot k's SETA activity: player 1 by X4's activity stop (md/modes.xml), players 2..N by the adapter's stop
/// on its own player (seta_stop_activity).
pub fn activity_stop(k: u32, player: Address) {
    if let Some(stop_test) = STATE.stop_test.get() {
        c_api::stop_test_call(stop_test, k, player);
        return;
    }
    if k == 1 {
        if c_api::activity_stop_ready() != 0 {
            c_api::activity_stop();
        } else {
            // the UI replay's hooks are not in
            fail(CText::of(c"no_activity_stop"));
        }
    } else {
        c_api::slot_activity_off(k);
    }
}

/// A requesting player's interruption: noted, and its activity ended (seta_interrupt).
pub fn interrupt(k: u32, player: Address, reason: i32) {
    note(k, reason);
    activity_stop(k, player);
}

/// X4's own cancel through our stub: X4's cancel runs; when it changed the speed word, the scope's player (slot
/// 1 when none) was interrupted (seta_cancel).
pub fn cancel(player: Address, reason: i32, x4_cancel: impl FnOnce()) {
    let speed = &data::timer_base::global::SPEED;
    let before = image::read_global::<u64>(speed).unwrap_or(0);
    x4_cancel();
    let after = image::read_global::<u64>(speed).unwrap_or(0);
    STATE.calls.x4_cancels.fetch_add(1, Ordering::SeqCst);
    if c_api::armed() != 0 && before != after {
        let k = slots_find::slot_of(player);
        note(if k != 0 { k } else { 1 }, reason);
    }
}

/// The activity setter entering SETA (X4's start): counted (seta_enter).
pub fn enter_count() {
    STATE.calls.enters.fetch_add(1, Ordering::SeqCst);
}

/// The activity setter leaving SETA (X4's ramp down): counted (seta_leave).
pub fn leave_count() {
    STATE.calls.leaves.fetch_add(1, Ordering::SeqCst);
}
