//! The Mindless vtable's answers for a leased gun (slots 15, 17, 18, 34): from this tick's record of its slot, on
//! every client; anything else is X4's answer (Weapon::Move asks them around the aim).
use x4::Address;
use x4::c::Opaque;

use super::assist_resolve::assist_target;
use super::c_api;
use super::record_read::{asked, gun_at, gun_of};
use super::state::{STATE, count};
use super::types::{LOCK_FRESH, STEER_ASSIST, STEER_MANUAL};

/// Slot 15, manual aim? Yes with the record's manual bit, and with its assist bit while the slot has an assist
/// target in the gun's range (paim_manual_get).
pub fn manual(controller: Address) -> u8 {
    count(&STATE.counts.manual_calls);
    if let Some((slot, _, steer)) = asked(controller) {
        let gun = gun_of(controller).map_or(Address::NULL, |(_, gun)| gun);
        if steer & STEER_MANUAL != 0
            || (steer & STEER_ASSIST != 0 && !assist_target(slot, gun, true).is_null())
        {
            count(&STATE.counts.manual_answers);
            return 1;
        }
    }
    c_api::manual_original(controller)
}

/// Slot 17: the slot's target inside the assist's own aim call; X4's answer (none) at any other time
/// (paim_target_get); `out` is X4's out word, answered back.
pub fn target(controller: Address, out: Address, weapon: Address) -> Address {
    count(&STATE.counts.target_calls);
    if !controller.is_null()
        && !out.is_null()
        && Opaque::of_value(controller.value()) == STATE.target_for.get()
        && x4::os::thread_id() == c_api::ui_thread()
    {
        out.store_plain::<usize>(STATE.target.get().value());
        count(&STATE.counts.target_answers);
        return out;
    }
    c_api::target_original(controller, out, weapon)
}

/// Slot 18: the slot's target at the gimbal's turn (`from` = the caller's return address), once, for the
/// controller whose aim just answered true; X4's answer (slot 17's: none) otherwise (paim_via_answer).
pub fn via(controller: Address, out: Address, weapon: Address, from: usize) -> Address {
    count(&STATE.counts.via_calls);
    if !controller.is_null()
        && !out.is_null()
        && Opaque::of_value(controller.value()) == STATE.turn_for.get()
        && from == c_api::turn_return()
        && x4::os::thread_id() == c_api::ui_thread()
    {
        let target = STATE.turn_target.get();
        STATE.turn_for.set(Opaque::NULL);
        STATE.turn_target.set(Opaque::NULL);
        if !target.is_null() {
            out.store_plain::<usize>(target.value());
            count(&STATE.counts.via_answers);
            return out;
        }
    }
    c_api::via_original(controller, out, weapon)
}

/// Slot 34, locked? pilot_aim_present's answer for own guns first; for ours whether the aim locked at this tick
/// or the one before (X4 keeps its flag until the next aim); else X4's no (paim_locked_answer).
pub fn locked(controller: Address, from: usize) -> u8 {
    count(&STATE.counts.lock_calls);
    let (answered, shown) = c_api::present_locked(controller, from);
    if answered {
        return shown;
    }
    if c_api::aim_armed() != 0
        && let Some((slot, index, gun)) = gun_at(controller)
        && !gun.is_null()
    {
        let lock = STATE.locks.at2(slot as usize - 1, index as usize);
        let now = c_api::issued();
        if lock.controller == Opaque::of_value(controller.value())
            && lock.locked != 0
            && lock.tick <= now
            && now - lock.tick < LOCK_FRESH
        {
            count(&STATE.counts.lock_answers);
            return 1;
        }
    }
    c_api::lock_original(controller)
}
