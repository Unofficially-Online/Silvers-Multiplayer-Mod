//! The stock record a slot applies at a step, or will apply (pilot_stock's staging ring and this client's capture
//! ring; consumed entries keep their bytes).
use core::ffi::c_uint;

use super::c_api::{self, PILOT_SLOTS, STOCK_RING};
use super::record::Record;
use super::types::HORIZON_MAX;

/// The staging ring's entry of `slot` (1..) for step `t`: its row and index (C's pstk_ring[slot - 1][t % PSTK_RING]).
fn staged_at(slot: c_uint, t: u64) -> (c_uint, c_uint) {
    (slot - 1, (t % STOCK_RING) as c_uint)
}

/// The record `slot` applies at step `t`, decoded into `record` (C's opred_record_applied; 0 none).
pub fn applied(slot: c_uint, t: u64, record: Option<&mut Record>) -> bool {
    if slot < 1 || slot > PILOT_SLOTS as c_uint {
        return false;
    }
    let (row, i) = staged_at(slot, t);
    c_api::staged_tick(row, i) == t
        && c_api::staged_length(row, i) != 0
        && c_api::staged_decode(row, i, record.expect("opred_record_applied r")) != 0
}

/// A record that applies at `t` > now (C's opred_record_pending): the own slot's from this client's capture ring,
/// another slot's once it has arrived (staged and not yet consumed).
pub fn pending(slot: c_uint, own: bool, t: u64, record: Option<&mut Record>) -> bool {
    if own {
        if c_api::delay_follows_rate() != 0 {
            // The delay follows the step rate: the capture whose record applies at t, if any.
            let mut capture = t.saturating_sub(1);
            while capture != 0 && t - capture <= u64::from(HORIZON_MAX + 2) {
                let i = (capture % STOCK_RING) as c_uint;
                if c_api::local_used(i) != 0
                    && c_api::local_capture(i) == capture
                    && c_api::local_apply(i) == t
                {
                    return c_api::local_decode(i, record.expect("opred_record_pending r")) != 0;
                }
                capture -= 1;
            }
            return false;
        }
        let delay = u64::from(c_api::delay());
        if t < delay {
            return false;
        }
        let i = ((t - delay) % STOCK_RING) as c_uint;
        return c_api::local_used(i) != 0
            && c_api::local_capture(i) == t - delay
            && c_api::local_apply(i) == t
            && c_api::local_decode(i, record.expect("opred_record_pending r")) != 0;
    }
    if slot < 1 || slot > PILOT_SLOTS as c_uint {
        return false;
    }
    let (row, i) = staged_at(slot, t);
    c_api::staged_present(row, i) != 0
        && c_api::staged_tick(row, i) == t
        && c_api::staged_decode(row, i, record.expect("opred_record_pending r")) != 0
}
