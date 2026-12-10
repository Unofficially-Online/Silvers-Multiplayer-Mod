//! The park: every body off the tree while anyone is up, back after SETTLE_TICKS of everyone seated; a
//! respawned seat's body after its own settle.
use x4::{CText, Ordering};

use super::bodies_apply::{connect_slot, disconnect_slot, disconnect_slot_as, seat_ok};
use super::pass_apply::take_tick;
use super::state::STATE;
use super::types::{LAST_SLOT, SETTLE_TICKS};
use super::{c_api, in_room};

/// Anyone off its seat now: slot 1 up (docked and at a post count as seated), a slot k walking or getting up in
/// this tick's records (pfbody_someone_up).
fn someone_up(tick: u64) -> bool {
    c_api::foot_up() != 0 || c_api::any_walking() != 0 || c_api::getup_due(tick) != 0
}

/// After slot 1's replay and the staging of slots 2..N, before their replay and X4's event phase: park, unpark
/// or a respawned seat's body; false: stop (185) (pfbody_guard).
pub fn guard(tick: u64) -> bool {
    let take = take_tick();
    if !STATE.armed.is_set() {
        return true;
    }
    if STATE.failed.is_set() {
        return false;
    }
    if tick < take || tick > c_api::pilot_stop() {
        return true;
    }
    // A join save after this step: X4 loads a save with one player only, so every body leaves the tree.
    let join_save = c_api::join_park_tick() != 0 && tick == c_api::join_park_tick();
    if join_save {
        c_api::set_join_park_tick(0);
        c_api::set_join_last_park(tick);
        c_api::count_join_park();
    }
    if someone_up(tick) || join_save {
        return park();
    }
    // A body whose seat is none any more (the death module takes it off before it ends a seat): off.
    for k in 2..=LAST_SLOT {
        if in_room(k) && !seat_ok(k) && !disconnect_slot(k) {
            return false;
        }
    }
    if STATE.parked.is_set() {
        return unpark(tick);
    }
    respawns_connect(tick)
}

/// Every body off the tree, the seats going on.
fn park() -> bool {
    STATE.seated_since.set(0);
    STATE.back.fill(0);
    if STATE.mask.get() == 0 {
        return true;
    }
    for k in 2..=LAST_SLOT {
        if !disconnect_slot_as(k, true) {
            return false; // parked: the seats go on
        }
    }
    if !STATE.parked.is_set() {
        STATE.parks.fetch_add(1, Ordering::SeqCst);
    }
    STATE.parked.set(true);
    STATE.stage.set(CText::of(c"parked"));
    true
}

/// Everyone seated: after SETTLE_TICKS the bodies back into their rooms.
fn unpark(tick: u64) -> bool {
    if STATE.seated_since.get() == 0 {
        STATE.seated_since.set(tick);
    }
    if tick < STATE.seated_since.get().wrapping_add(SETTLE_TICKS) {
        return true;
    }
    for k in 2..=LAST_SLOT {
        if seat_ok(k) && !in_room(k) && !connect_slot(k) {
            return false;
        }
    }
    STATE.parked.set(false);
    STATE.seated_since.set(0);
    STATE.back.fill(0);
    STATE.unparks.fetch_add(1, Ordering::SeqCst);
    STATE.stage.set(CText::of(c"live"));
    true
}

/// A seat again while the other bodies stayed (a respawn): its body after SETTLE_TICKS.
fn respawns_connect(tick: u64) -> bool {
    for k in 2..=LAST_SLOT {
        let slot = k as usize;
        if !seat_ok(k) || in_room(k) {
            STATE.back.set_at(slot, 0);
            continue;
        }
        if STATE.back.at(slot) == 0 {
            STATE.back.set_at(slot, tick);
        }
        if tick < STATE.back.at(slot).wrapping_add(SETTLE_TICKS) {
            continue;
        }
        if !connect_slot(k) {
            return false;
        }
        STATE.back.set_at(slot, 0);
        STATE.returns.fetch_add(1, Ordering::SeqCst);
    }
    true
}
