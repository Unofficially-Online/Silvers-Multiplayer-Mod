//! The HUD's own call (GetPlayerSpeed in the own slot's presentation): the targeted speed from the predicted
//! setpoint, boost and travel from the standing intents, and inside a response the drawn ship's speed. Float
//! operations in C's order and width (the prove pass compares `speed` bit for bit).
use super::bank_read::toggle;
use super::c_api;
use super::channels_resolve::channel;
use super::levels_latch;
use super::setpoint_compute::{clamp, predict};
use super::state::STATE;
use super::types::{
    ABSTAIN_READ, ABSTAINS, ACCEL_MIN_MPS, BOOST, Bank, DV_MIN_MPS, DV_SPEED_MAX_MPS, Observation,
    PILOT_SLOTS, RESP_GRACE_TICKS, RESP_MAX_TICKS, RESP_REACHED, RING, TRAVEL, ZERO,
};

/// own_predict's displayed forward speed less the simulated one, and the simulated speed's last step (the step it
/// shows, or the one before when this tick's has not been made yet; othr_display_dv).
fn display_dv(slot: u32, t: u64) -> Option<(f64, f64)> {
    if !(1..=PILOT_SLOTS).contains(&slot) {
        return None;
    }
    let display = c_api::opred_display_tick(slot);
    if c_api::opred_enabled(slot) == 0
        || c_api::opred_ready(slot) == 0
        || c_api::opred_have_end(slot) == 0
        || (display != t && display.wrapping_add(1) != t)
    {
        return None;
    }
    let before = display.wrapping_sub(1);
    let end_rate = c_api::opred_end_forward_rate(slot);
    if c_api::entry_tick(slot, display) != display
        || c_api::entry_rates_valid(slot, display) == 0
        || !end_rate.is_finite()
        || !c_api::entry_forward_rate(slot, display).is_finite()
    {
        return None;
    }
    let rate = c_api::entry_forward_rate(slot, display);
    let dv = end_rate - rate;
    let accel = if c_api::entry_tick(slot, before).wrapping_add(1) == c_api::entry_tick(slot, display)
        && c_api::entry_rates_valid(slot, before) != 0
        && c_api::entry_forward_rate(slot, before).is_finite()
    {
        rate - c_api::entry_forward_rate(slot, before)
    } else {
        0.0
    };
    Some((dv, accel))
}

/// -1, 0 or 1 by `gap` beyond the reached margin.
fn toward(gap: f64) -> i32 {
    if gap.abs() >= RESP_REACHED { if gap > 0.0 { 1 } else { -1 } } else { 0 }
}

/// GetPlayerSpeed's actual, targeted, m/s, boosting, travel in `input`; what the HUD shows in `out`. True when the
/// own slot answered (othr_speed).
pub fn speed(input: &[f64; 5], out: &mut [f64; 5]) -> bool {
    *out = *input;
    STATE.counts.calls.bump();
    if !STATE.arming.armed.is_set()
        || c_api::opred_armed() == 0
        || c_api::stats_active() == 0
        || c_api::join_catching_up() != 0
    {
        return false;
    }
    let k = STATE.arming.slot.get();
    if !c_api::presenting(k) {
        STATE.counts.outside.bump();
        return false;
    }
    let t = c_api::pstk_frame_tick();
    let issued = c_api::stats_issued();
    if t == 0 || t.wrapping_add(1) < issued || t > issued {
        STATE.counts.stale.bump();
        return false;
    }
    if input.iter().any(|v| !v.is_finite()) {
        return false;
    }
    let b_sim = u8::from(input[3] != 0.0);
    let tr_sim = u8::from(input[4] != 0.0);
    STATE.model.observations.set_at(
        (t % RING as u64) as usize,
        Observation {
            tick: t,
            actual: input[0] as f32,
            targeted: input[1] as f32,
            mps: input[2],
            boost: b_sim,
            travel: tr_sim,
            valid: 1,
        },
    );
    levels_latch::note(BOOST, t, b_sim);
    levels_latch::note(TRAVEL, t, tr_sim);
    let mut b = Bank::ZEROED;
    let mut s_pred = 0.0f64;
    let mut partial = 0u32;
    let why = predict(k, t, c_api::pilot_delay(), &mut b, &mut s_pred, None, &mut partial);
    if why < ABSTAINS {
        STATE.counts.abstains.bump_at(why as usize);
    }
    if partial != 0 {
        STATE.counts.partial.bump();
    }
    let (b_shown, bi) = channel(BOOST, k, t, b_sim, toggle());
    let (tr_shown, ti) = channel(TRAVEL, k, t, tr_sim, false);
    let mut targeted = input[1];
    if tr_shown != 0 {
        targeted = 2.0;
    } else if b_shown != 0 {
        targeted = 1.0;
    } else if why == ABSTAINS {
        targeted = s_pred;
    } else if (tr_sim != 0 || b_sim != 0) && why != ABSTAIN_READ {
        targeted = f64::from(b.desired); // shown off: vfunc13's answer without it
    }
    out[1] = clamp(targeted, -1.0, 3.0);
    out[3] = f64::from(b_shown);
    out[4] = f64::from(tr_shown);
    // The drawn ship's speed only inside the response, from half a metre per second, never with the travel drive
    // charging or running and never from travel speeds; the m/s answer moves by whole numbers.
    let mut dv = 0.0f64;
    let mut accel = 0.0f64;
    let trend = if why == ABSTAINS { s_pred - f64::from(b.s) } else { 0.0 };
    let have_dv = tr_sim == 0
        && tr_shown == 0
        && input[2].abs() < DV_SPEED_MAX_MPS
        && match display_dv(k, t) {
            Some((d, a)) => {
                dv = d;
                accel = a;
                true
            }
            None => false,
        };
    response_update(why, t, &b, s_pred, input[0], trend, accel, [b_sim, b_shown, tr_sim, tr_shown]);
    let response = STATE.shown.response.get();
    let gap_now = response.target - input[0];
    let direction = if response.active != 0 { toward(gap_now) } else { 0 };
    let seg = if input[0] < 0.0 { 0usize } else { 1 };
    let slope = STATE.model.slope.at(seg);
    if have_dv
        && direction != 0
        && input[0] >= -1.0
        && input[0] <= 1.0
        && STATE.model.slope_known.at(seg) != 0
        && slope > 0.0
        && dv.abs() >= DV_MIN_MPS
        && (if dv > 0.0 { 1 } else { -1 }) == direction
    {
        let room = gap_now / slope; // m/s to the target's speed
        if direction > 0 && dv > room {
            dv = room;
        }
        if direction < 0 && dv < room {
            dv = room;
        }
        out[0] = clamp(input[0] + dv * slope, -1.0, 1.0);
        out[2] = input[2] + c_api::nearbyint(dv);
        STATE.shown.resp_led.bump();
    }
    let changed = (0..5).any(|i| out[i] != input[i]);
    if changed {
        STATE.counts.adjusted.bump();
    }
    answer_note(t, &b, s_pred, input, out, dv, [b_sim, b_shown, tr_sim, tr_shown], changed || bi || ti);
    true
}

/// Opens, keeps or ends the response (C's block in othr_speed): an own pending input opens it; boost, travel, an
/// unpredicted or moved setpoint, the target reached, no speed-up after RESP_GRACE ticks, or RESP_MAX end it.
#[allow(clippy::too_many_arguments)]
fn response_update(
    why: u32,
    t: u64,
    b: &Bank,
    s_pred: f64,
    actual: f64,
    trend: f64,
    accel: f64,
    levels: [u8; 4],
) {
    let mut response = STATE.shown.response.get();
    let toward = toward(response.target - actual);
    if why != ABSTAINS || levels.iter().any(|&l| l != 0) {
        response.active = 0;
    } else if trend.abs() >= ZERO {
        if response.active == 0 {
            STATE.shown.resp_opened.bump();
        }
        response.active = 1;
        response.last = t;
        response.target = s_pred;
    } else if response.active != 0
        && ((f64::from(b.s) - response.target).abs() >= ZERO
            || toward == 0
            || t > response.last.wrapping_add(RESP_MAX_TICKS)
            || (t > response.last.wrapping_add(RESP_GRACE_TICKS)
                && accel * f64::from(toward) < ACCEL_MIN_MPS))
    {
        response.active = 0;
    }
    STATE.shown.response.set(response);
}

/// The last call's answer for the rows (othr_last), with this tick's call count and m/s ranges.
#[allow(clippy::too_many_arguments)]
fn answer_note(
    t: u64,
    b: &Bank,
    s_pred: f64,
    input: &[f64; 5],
    out: &[f64; 5],
    dv: f64,
    levels: [u8; 4],
    valid: bool,
) {
    let mut last = STATE.shown.last.get();
    if last.tick != t {
        last.calls = 0;
        last.mps_lo = input[2];
        last.mps_hi = input[2];
        last.shown_lo = out[2];
        last.shown_hi = out[2];
    }
    last.calls = last.calls.wrapping_add(1);
    if input[2] < last.mps_lo {
        last.mps_lo = input[2];
    }
    if input[2] > last.mps_hi {
        last.mps_hi = input[2];
    }
    if out[2] < last.shown_lo {
        last.shown_lo = out[2];
    }
    if out[2] > last.shown_hi {
        last.shown_hi = out[2];
    }
    let response = STATE.shown.response.get();
    last.tick = t;
    last.s_sim = f64::from(b.s);
    last.s_shown = s_pred;
    last.t_sim = input[1];
    last.t_shown = out[1];
    last.actual_sim = input[0];
    last.actual_shown = out[0];
    last.mps_sim = input[2];
    last.mps_shown = out[2];
    last.dv = dv;
    last.b_sim = i32::from(levels[0]);
    last.b_shown = i32::from(levels[1]);
    last.tr_sim = i32::from(levels[2]);
    last.tr_shown = i32::from(levels[3]);
    last.valid = i32::from(valid);
    last.resp = response.active;
    last.resp_target = response.target;
    STATE.shown.last.set(last);
}
