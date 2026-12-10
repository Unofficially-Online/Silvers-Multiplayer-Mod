//! Arming, on the UI thread before the first tick: the foot slots after gate.pilot_foot and the stock slots, the chair,
//! the seed and the settle parts after them; an identical re-arm answers 1.
use x4::CText;

use super::armed;
use super::c_api::{self, ChairFunctions, Functions};
use super::pins_verify;
use super::state::{ENTRIES, STATE};

/// A refusal with this reason in pstk_arm_why; always false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    c_api::arm_refuse(CText::of(why)) != 0
}

/// Before the first tick, on the UI thread.
fn early_on_ui_thread() -> bool {
    c_api::issued() == 0 && x4::os::thread_id() == c_api::ui_thread()
}

/// The foot slots armed with the functions in the state (pfslot_arm_using; C tests set fakes first).
pub fn arm_using() -> bool {
    if armed() {
        return true;
    }
    if c_api::foot_armed() == 0 {
        return refuse(c"foot_slots_without_foot");
    }
    if c_api::slots_armed() == 0 || c_api::slot_mask() & !1 == 0 {
        return refuse(c"foot_slots_without_slots");
    }
    if !STATE.functions.get().complete() {
        return refuse(c"foot_slots_functions");
    }
    for k in 0..ENTRIES {
        STATE.slots[k].clear();
    }
    STATE.dying_skips.store(0, x4::Ordering::SeqCst);
    for counter in [&STATE.seeded, &STATE.unseeded, &STATE.settled, &STATE.walk_keys, &STATE.seat_clicks] {
        counter.store(0, x4::Ordering::SeqCst);
    }
    STATE.failed.set(false);
    STATE.hook_installed.set(false);
    STATE.update_tick.set(0);
    STATE.stage.set(CText::of(c"armed"));
    c_api::set_why(CText::of(c"-"));
    c_api::set_armed(1);
    true
}

/// gate.pilot_foot_slots(): the pins, X4's functions, then `arm_using` (pfslot_arm).
pub fn arm() -> bool {
    if !armed() {
        if c_api::issued() != 0 {
            return refuse(c"foot_slots_after_first_tick");
        }
        if x4::os::thread_id() != c_api::ui_thread() {
            return refuse(c"thread");
        }
        if !pins_verify::slot_pins() {
            c_api::arm_why_pins(c_api::pin_failed_rva());
            return false;
        }
        STATE.functions.set(Functions::from_image());
    }
    arm_using()
}

/// gate.pilot_foot_seed(): a placing stand-up's base pose from the slot's own seat (pfslot_seed_arm).
pub fn seed_arm() -> bool {
    if STATE.seed_on.is_set() {
        return true; // an identical re-arm (the UI's reload)
    }
    if !early_on_ui_thread() {
        return refuse(c"late_or_thread");
    }
    if !armed() {
        return refuse(c"foot_slots");
    }
    STATE.seed_on.set(true);
    true
}

/// gate.pilot_foot_settle(): the STOPGAP of a second stand-up (pfslot_settle_arm).
pub fn settle_arm() -> bool {
    if STATE.settle_on.is_set() {
        return true; // an identical re-arm (the UI's reload)
    }
    if !early_on_ui_thread() {
        return refuse(c"late_or_thread");
    }
    if !armed() {
        return refuse(c"foot_slots");
    }
    STATE.settle_on.set(true);
    true
}

/// The chair armed with the functions in the state (pchair_arm_using; C tests set fakes first).
pub fn chair_arm_using() -> bool {
    if STATE.chair_armed.is_set() {
        return true;
    }
    if !armed() {
        return refuse(c"chair_without_foot_slots");
    }
    if !STATE.chair_functions.get().complete() {
        return refuse(c"chair_functions");
    }
    for k in 0..ENTRIES {
        STATE.chairs[k].clear();
    }
    STATE.chair_digest.set(super::types::CHAIR_DOMAIN);
    STATE.chair_hold.set(false);
    c_api::set_chair_failed(0);
    STATE.chair_stage.set(CText::of(c"live"));
    STATE.chair_why.set(CText::of(c"-"));
    STATE.chair_armed.set(true);
    true
}

/// gate.pilot_chair(): the chair's pins, X4's functions, then `chair_arm_using` (pchair_arm).
pub fn chair_arm() -> bool {
    if !STATE.chair_armed.is_set() {
        if c_api::issued() != 0 {
            return refuse(c"chair_after_first_tick");
        }
        if x4::os::thread_id() != c_api::ui_thread() {
            return refuse(c"thread");
        }
        if !pins_verify::chair_pins() {
            c_api::arm_why_chair_pins(c_api::pin_failed_rva());
            return false;
        }
        STATE.chair_functions.set(ChairFunctions::from_image());
    }
    chair_arm_using()
}
