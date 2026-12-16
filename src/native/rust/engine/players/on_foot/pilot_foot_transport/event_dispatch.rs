//! X4's transporter event and carry, wrapped: an event whose target a slot noted is that slot's for the length of
//! X4's dispatch, and in that dispatch the container handler's carry moves the slot's player instead of X4's search.
use x4::Address;
use x4::data::perform_transporter_transition_event;

use super::c_api;
use super::slot_carry::{Outcome, slot_carry};
use super::state::STATE;
use super::travel_note::take;
use super::types::LAST_SLOT;

/// The event's dispatch: the noted slot (2..N) is current around X4's own dispatch, nested calls restored
/// (pftr_dispatch).
pub fn dispatch(event: Address, run_native: impl FnOnce()) {
    let mut k = 0;
    if c_api::installed() != 0 && !event.is_null() {
        let target = event.offset(perform_transporter_transition_event::TARGET_ID).read::<u64>();
        if let Some(to) = target.filter(|&to| to != 0) {
            k = take(to);
        }
    }
    let was = STATE.current.get();
    STATE.current.set(if (2..=LAST_SLOT).contains(&k) { k } else { 0 });
    run_native();
    STATE.current.set(was);
}

/// The handler's call of X4's carry: a slot's event with no entity given carries that slot's player and counts
/// what it did; anything else is X4's own carry (pftr_carry). `ends` = from, from connection, to, to connection.
pub fn carry(ends: [Address; 4], entity: Address, time: f64, run_native: impl FnOnce()) {
    let k = STATE.current.get();
    let [from, source, to, target] = ends;
    // the booth snapshots before and after it (status booth=, release 7c2bf1c34)
    c_api::snap_carry(if k != 0 { k } else { 1 }, from, source, to, target);
    if k != 0 && entity.is_null() {
        match slot_carry(k, ends, time) {
            Outcome::Carried => c_api::count_carried(),
            Outcome::Idle => c_api::count_idle(),
            Outcome::Skipped => c_api::count_skipped(),
        }
    } else {
        run_native();
    }
    rest_after(ends);
    c_api::snap_carried(if k != 0 { k } else { 1 }, from, source, to, target);
}

/// Both terminals can block the next player even after the local effects have ended.
pub fn rest_after([from, source, to, target]: [Address; 4]) {
    let rested = c_api::rest_all(from, source, to, target);
    c_api::count_rest(rested);
}
