//! The per-tick pass: bodies off before the seats' release (phase 0 at stop+1), the kill guard and the bodies
//! in before the first tick of the take (phase 1 at take-1), the live checks in between.
use x4::{CText, Ordering};

use super::bodies_apply::{connect_slot, disconnect_slot, seat_ok};
use super::state::STATE;
use super::types::{LAST_SLOT, slot_bit};
use super::{c_api, fail, in_room, kill_install, kill_restore, kill_verify, parent_of};

/// The tick slots 2..N's records start being taken: pilot_start - PILOT_SUPPRESS_LEAD (C's unsigned wrap).
pub fn take_tick() -> u64 {
    c_api::pilot_start().wrapping_sub(c_api::suppress_lead())
}

/// The pass of `tick`: phase 0 before the slots' part, phase 1 after it; false: stop (185) (pfbody_pass).
pub fn pass(tick: u64, phase: i32) -> bool {
    let take = take_tick();
    if !STATE.armed.is_set() {
        return true;
    }
    if STATE.failed.is_set() {
        return false;
    }
    if phase == 0 {
        return release(tick);
    }
    if tick.wrapping_add(1) == take {
        return connect_all(take);
    }
    if tick >= take && tick <= c_api::pilot_stop() {
        return check_live();
    }
    true
}

/// Phase 0 at stop+1: every body off before the seats' release, then the kill site back to X4's.
fn release(tick: u64) -> bool {
    if tick != c_api::pilot_stop().wrapping_add(1) {
        return true;
    }
    for k in 2..=LAST_SLOT {
        if !disconnect_slot(k) {
            return false;
        }
    }
    if !kill_restore::uninstall() {
        return fail(c"body_kill_restore"); // no body left for it to guard
    }
    STATE.stage.set(CText::of(c"released"));
    true
}

/// Phase 1 at take-1: the kill guard, then every enrolled seat's body into its room.
fn connect_all(take: u64) -> bool {
    if !kill_install::install() {
        return fail(c"body_kill_install"); // before the first body is in a room
    }
    // A seat without a cockpit room has no player slot to sit at: no body (counted), not a stop.
    for k in 2..=LAST_SLOT {
        if c_api::slot_mask() & slot_bit(k) == 0 || c_api::slot_enrolled(k, take) == 0 {
            continue; // absent (hot join): its body after its seat
        }
        if !seat_ok(k) {
            STATE.roomless.fetch_add(1, Ordering::SeqCst);
            continue;
        }
        c_api::join_mark(k, 0);
        let ok = connect_slot(k);
        c_api::join_mark(k, 1);
        if !ok {
            return false;
        }
    }
    STATE.stage.set(CText::of(c"connected"));
    true
}

/// A live pass: the kill guard intact, every body seated and still under its room.
fn check_live() -> bool {
    STATE.checks.fetch_add(1, Ordering::SeqCst);
    if !kill_verify::intact() {
        return fail(c"body_kill_lost");
    }
    for k in 2..=LAST_SLOT {
        if !in_room(k) {
            continue;
        }
        if c_api::slot_seated(k) == 0 {
            return fail(c"body_unseated");
        }
        if parent_of(c_api::slot_player(k)) != c_api::slot_room(k) {
            return fail(c"body_moved");
        }
    }
    STATE.stage.set(CText::of(if STATE.parked.is_set() { c"parked" } else { c"live" }));
    true
}
