//! A new schedule entry from a permit, at receive time: checked, written into the ring, and the plan's pilot delay
//! adopted before the first gated step (wire pilot records only).
use x4::CText;

use super::c_api::{
    issued_tick, opred_delay_adopted, pearly_ready, pilot_config_valid, pilot_delay_covers_wire,
    pilot_wire_armed, predict_armed, set_pilot_delay, set_pilot_delay_follows_lag, set_window_k,
};
use super::entries_verify::entry_valid;
use super::schedule_resolve::{entry, first_affected, set_entry};
use super::state::STATE;
use super::types::{Entry, STOP_PILOT, STOP_PLAN};

/// Records why a permit or entry was refused (C's adapt_why).
pub fn refuse(why: &'static core::ffi::CStr) {
    STATE.why.set(CText::of(why));
}

/// Arms the pilot modules with the plan's delay (C's adapt_pilot_adopt): true, or false when they cannot take it.
fn pilot_adopt(plan: &Entry) -> bool {
    if !pilot_wire_armed() {
        return true; // no wire pilot records: the delay is not used
    }
    if predict_armed() || issued_tick() != 0 {
        return false; // the prediction horizon is the armed delay
    }
    if plan.pilot < plan.lag.wrapping_add(1) && !pearly_ready() {
        return false; // players/input/pilot_early.h stages stock records only
    }
    if !pilot_config_valid(plan.pilot) || !pilot_delay_covers_wire(plan.pilot, plan.lag.wrapping_sub(1)) {
        return false;
    }
    set_pilot_delay(plan.pilot);
    opred_delay_adopted();
    true
}

/// Takes `e` as the next entry (C's adapt_adopt): 0, or the stop reason. The ring slot is written before the late
/// check and given back only on "entry_late", as C.
pub fn adopt(e: &Entry, completed: u64) -> u32 {
    if !entry_valid(e) {
        refuse(c"entry_refused");
        return STOP_PLAN;
    }
    let epoch = STATE.epoch.get();
    let held = entry(epoch);
    set_entry(epoch, *e); // counted below, once accepted
    if epoch != 0 {
        let follows = e.pilot != entry(epoch - 1).pilot;
        // Ahead of every tick it changes: this client has not sealed one of them.
        let first = first_affected(epoch);
        if first <= completed {
            set_entry(epoch, held);
            refuse(c"entry_late");
            return STOP_PLAN;
        }
        // Wire pilot records keep the plan's delay: a quiet tick would leave an apply tick unrecorded.
        if pilot_wire_armed() && first < e.start && !follows {
            refuse(c"pilot_quiet");
            return STOP_PILOT;
        }
    } else if !pilot_adopt(e) {
        refuse(c"pilot_delay");
        return STOP_PILOT;
    }
    if epoch != 0 && e.pilot != entry(epoch - 1).pilot {
        STATE.follows.set(1);
        set_pilot_delay_follows_lag(); // from here a record's delay is its proposal's lag
    }
    STATE.epoch.set(epoch + 1);
    if epoch + 1 == 1 {
        set_window_k(e.lag.wrapping_sub(1));
    }
    0
}
