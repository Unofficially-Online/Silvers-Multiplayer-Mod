//! The horizon follows the delay: an adaptive plan's replacement of it, or the delay that follows the step rate.
use super::c_api;
use super::state::STATE;
use super::types::HORIZON_MAX;

/// An adaptive plan replaced the delay armed at the menu: the horizon follows (C's opred_delay_adopted; arrives
/// with tick 0's permits, before any prediction).
pub fn delay_adopted() {
    if STATE.arming.armed.get() == 0 {
        return;
    }
    let delay = c_api::delay();
    let cap = STATE.arming.cap.get();
    let h = if delay < cap { delay } else { cap };
    STATE.arming.horizon.set(if h > HORIZON_MAX { HORIZON_MAX } else { h });
}

/// The delay that follows the step rate: the horizon reaches the record captured in this step (C's
/// opred_delay_follows; the drawn lead goes there by OPRED_RAMP a step as ever).
pub fn delay_follows(tick: u64) {
    if c_api::delay_follows_rate() == 0 {
        return;
    }
    let mut h = c_api::delay_for(tick);
    if h > STATE.arming.cap.get() {
        h = STATE.arming.cap.get();
    }
    if h > HORIZON_MAX {
        h = HORIZON_MAX;
    }
    if h != 0 {
        STATE.arming.horizon.set(h);
    }
}
