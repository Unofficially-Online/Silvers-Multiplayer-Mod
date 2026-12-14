//! The dynamic step rate's hooks (core/tick_rate.h): when the rate switches, the display clock's step periods
//! scale by the periods' ratio and the prediction models take the new step; and the load one more drawn frame
//! puts on a step, for the rate's choice. Nothing of the simulation changes here. Main thread.
use super::c_api;
use super::types::{RF_MARGIN_US, RMID_COST_US};

/// C's gate_rate_switched: the rate went from `from` to `to` Hz (nothing when either is 0).
pub fn rate_switched_compute(from: u32, to: u32) {
    if from == 0 || to == 0 {
        return;
    }
    let scale = |period: i64| period.wrapping_mul(i64::from(from)) / i64::from(to);
    for word in [c_api::MidWord::Period, c_api::MidWord::Unit, c_api::MidWord::UnitGap] {
        let was = c_api::mid_load(word);
        if was > 0 {
            c_api::mid_store(word, scale(was));
        }
    }
    let mut periods = c_api::rmid_period_ph.get();
    let mut units = c_api::rmid_unit_ph.get();
    for (period, unit) in periods.iter_mut().zip(units.iter_mut()) {
        *period = scale(*period);
        *unit = scale(*unit);
    }
    c_api::rmid_period_ph.set(periods);
    c_api::rmid_unit_ph.set(units);
    let current = c_api::mid_load(c_api::MidWord::Current);
    if current > 0 {
        c_api::mid_store(c_api::MidWord::Current, scale(current));
    }
    c_api::own_predict_rate_switched(from, to);
    c_api::pilot_predict_rate_switched(from, to);
}

/// C's gate_rate_frame_us: what one more drawn frame takes here (us), a render-only or a midstep one; 0 while
/// no extra frames are drawn.
pub fn frame_cost_compute() -> u64 {
    if c_api::frames_fps() == 0 || c_api::parked() || !c_api::frames_ready() {
        return 0;
    }
    let gap_estimate = c_api::frames_estimate();
    let gap = if c_api::frames_drawn() != 0 && gap_estimate > 0 {
        c_api::frames_us(gap_estimate).wrapping_add(RF_MARGIN_US)
    } else {
        0
    };
    let mid_estimate = c_api::mid_estimate();
    let mid = if mid_estimate > 0 { c_api::frames_us(mid_estimate) } else { 0 };
    if gap > mid {
        gap
    } else if mid != 0 {
        mid
    } else {
        RMID_COST_US
    }
}
