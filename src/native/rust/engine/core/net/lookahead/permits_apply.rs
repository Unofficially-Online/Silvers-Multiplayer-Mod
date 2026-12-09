//! The held permit of a tick becomes the tick's inputs (the proposals of tick-1-k); with peer links never more than
//! m ticks past the permits, else the peer records.
use core::ffi::c_int;

use super::c_api::{clients, copy_permit_blob_to_input, peer_holds, peer_take, pilot_drop_note, window_k};
use super::reports_write::slot_of;
use super::state::STATE;

/// Takes the permit of `tick` (C's lookahead_take): 1 when its blobs became the inputs, 0 when peer links hold the
/// tick, else peer links' answer for it.
pub fn take(tick: u64) -> c_int {
    if peer_holds(tick) {
        return 0;
    }
    let slot = slot_of(tick);
    let held = STATE.permits.with_mut(|permits| permits[slot].used != 0 && permits[slot].tick == tick);
    if !held {
        return peer_take(tick);
    }
    for i in 0..clients() {
        copy_permit_blob_to_input(slot, i);
    }
    let mask = STATE.permits.with_mut(|permits| permits[slot].mask);
    STATE.dropped_mask.set(STATE.dropped_mask.get() | mask);
    let k = u64::from(window_k());
    if mask != 0 && tick > k {
        pilot_drop_note(mask, tick - 1 - k); // the proposals this permit carries
    }
    STATE.permits.with_mut(|permits| permits[slot].used = 0);
    1
}
