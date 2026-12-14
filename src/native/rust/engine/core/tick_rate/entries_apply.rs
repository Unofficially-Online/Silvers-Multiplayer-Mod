//! Applying the pending entry at its step (the main thread: gate_step, after the pace hold, before FrameTick).
use core::ffi::c_uint;

use x4::CText;

use super::c_api::{
    pace_count, pace_origin, rate_switched, set_pace_count, set_pace_origin, set_tick_hz, tick_dt, tick_hz,
};
use super::state::{STATE, held};
use super::types::STOP_REASON;

/// The dt of step `tick`: the pending entry's rate from its step on, the last switch's old rate before that
/// switch, else the rate now (C's gate_tick_dt_at; the own ship's path ahead).
pub fn dt_at(tick: u64) -> f64 {
    if STATE.pending.get() != 0 {
        let entry = held(STATE.epoch.get());
        if tick >= entry.start {
            return 1.0 / f64::from(entry.hz);
        }
    }
    if STATE.switches.get() != 0 && tick < STATE.last_tick.get() && STATE.last_from.get() != 0 {
        return 1.0 / f64::from(STATE.last_from.get());
    }
    tick_dt()
}

/// Moves tick's pace schedule on from the deadline just held at `old_hz`: the next deadline is one new step later
/// (C's gate_pace_rebase on gate_pace).
fn rebase_pace(freq: i64, old_hz: c_uint) {
    if pace_origin() == 0 || old_hz == 0 {
        return;
    }
    let held_for = (pace_count() as i64).wrapping_mul(freq) / i64::from(old_hz);
    set_pace_origin(pace_origin().wrapping_add(held_for));
    set_pace_count(0);
}

/// At step `tick`: applies the pending entry when `tick` is its step (C's trate_step). 0, or the stop reason.
/// Order as C: the dt word, the pace rebase, the rate, the counts, then the presentation hook.
pub fn step(tick: u64, freq: i64) -> c_uint {
    if STATE.pending.get() == 0 {
        return 0;
    }
    let entry = held(STATE.epoch.get());
    if tick < entry.start {
        return 0;
    }
    if tick > entry.start {
        STATE.why.set(CText::of(c"missed"));
        return STOP_REASON;
    }
    STATE.pending.set(0);
    if entry.hz == tick_hz() {
        return 0;
    }
    let from = tick_hz();
    if let Some(write_dt) = STATE.write_dt.get()
        && write_dt(entry.hz) == 0
    {
        STATE.why.set(CText::of(c"dt_word"));
        return STOP_REASON;
    }
    rebase_pace(freq, from);
    set_tick_hz(entry.hz);
    STATE.switches.bump();
    STATE.last_tick.set(tick);
    STATE.last_from.set(from);
    STATE.last_to.set(entry.hz);
    if entry.hz < STATE.hz_lo.get() {
        STATE.hz_lo.set(entry.hz);
    }
    if entry.hz > STATE.hz_hi.get() {
        STATE.hz_hi.set(entry.hz);
    }
    rate_switched(from, entry.hz);
    0
}
