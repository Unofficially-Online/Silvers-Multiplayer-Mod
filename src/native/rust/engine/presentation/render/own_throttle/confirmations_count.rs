//! Confirmations, once per tick: how long the simulation took to show an applied intent; the grace follows the
//! longest lag.
use super::bank_read::toggle;
use super::c_api;
use super::channels_resolve::intent;
use super::levels_latch;
use super::state::STATE;
use super::types::{BOOST, GRACE_MAX_TICKS, GRACE_MIN_TICKS, Record};

/// Counts the confirmation of channel `ch` at `t` when its level changed there (othr_confirm).
pub fn confirm(ch: usize, slot: u32, t: u64) {
    let Some(now) = levels_latch::at(ch, t) else {
        return;
    };
    let Some(before) = levels_latch::at(ch, t.wrapping_sub(1)) else {
        return;
    };
    if now == before {
        return;
    }
    let mut back = 0u32;
    while back < GRACE_MAX_TICKS && u64::from(back) < t {
        let tick = t - u64::from(back);
        back += 1;
        let mut r = Record::ZEROED;
        if !c_api::record_applied_into(slot, tick, &mut r) {
            continue;
        }
        let (any, after) = intent(ch, &r, ch == BOOST && toggle(), before);
        if !any || after != now {
            continue;
        }
        STATE.counts.confirmed.bump_at(ch);
        let lag = back - 1;
        if lag > STATE.model.lag_max_ticks.get() {
            STATE.model.lag_max_ticks.set(lag);
        }
        let g = STATE.model.lag_max_ticks.get().wrapping_add(2);
        STATE.model.grace_ticks.set(g.clamp(GRACE_MIN_TICKS, GRACE_MAX_TICKS));
        return;
    }
}
