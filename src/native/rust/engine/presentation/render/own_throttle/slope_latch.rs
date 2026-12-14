//! The speed fraction's slope per m/s and per segment (reverse, 0..1, 1..2 boost, 2..3 travel), from the HUD's
//! answer of a tick and own_predict's simulated forward speed.
use super::c_api;
use super::state::STATE;
use super::types::{PILOT_SLOTS, RING};

/// The segment of a speed fraction (othr_segment).
pub fn segment(f: f64) -> usize {
    if f < 0.0 {
        0
    } else if f < 1.0 {
        1
    } else if f < 2.0 {
        2
    } else {
        3
    }
}

/// own_predict's simulated forward speed of `slot` at `tick` (othr_forward_sim).
fn forward_sim(slot: u32, tick: u64) -> Option<f64> {
    if !(1..=PILOT_SLOTS).contains(&slot) {
        return None;
    }
    c_api::forward_rate(slot, tick)
}

/// Learns the slope of the segment the HUD's answer at `t` lies in (othr_learn_slope).
pub fn learn_slope(slot: u32, t: u64) {
    let o = STATE.model.observations.at((t % RING as u64) as usize);
    let q = STATE.model.observations.at((t.wrapping_sub(1) % RING as u64) as usize);
    if o.valid == 0 || o.tick != t {
        return;
    }
    let Some(v) = forward_sim(slot, t) else {
        return;
    };
    let actual = f64::from(o.actual);
    let seg = segment(actual);
    let mut slope = f64::NAN;
    if (seg == 1 && v > 5.0 && actual > 0.02 && actual < 0.98) || (seg == 0 && v < -5.0) {
        slope = actual / v;
    } else if q.valid != 0
        && q.tick == t.wrapping_sub(1)
        && segment(f64::from(q.actual)) == seg
        && let Some(w) = forward_sim(slot, t.wrapping_sub(1))
        && (v - w).abs() > 1.0
    {
        slope = f64::from(o.actual - q.actual) / (v - w); // C: float - float, then double
    }
    if !slope.is_finite() || slope <= 0.0 {
        return;
    }
    let mut slopes = STATE.model.slope.get();
    let mut known = STATE.model.slope_known.get();
    slopes[seg] = if known[seg] != 0 { slopes[seg] + 0.2 * (slope - slopes[seg]) } else { slope };
    known[seg] = 1;
    STATE.model.slope.set(slopes);
    STATE.model.slope_known.set(known);
}
