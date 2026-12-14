//! Learning once per tick in the probe's frame: the fits' samples from clean ticks, vfunc33's place against the key
//! step, and the errors of the smoothing rule and of the motion path. Float operations in C's order (the prove
//! pass compares `learn` bit for bit).
use x4::data::{input, input_mapping as ids};

use super::abstain_resolve::abstain;
use super::c_api;
use super::clock_read::{now, tick_dt};
use super::fits_compute::{self, axis_features, key_features, wheel_features};
use super::records_read::held_state;
use super::setpoint_compute::{order_b, run_start, sign, smoothed, tick};
use super::state::STATE;
use super::types::{
    ABSTAINS, Bank, FIT_AXIS, FIT_DOWN, FIT_UP, FIT_WHEEL, Held, KIND_ACTION, KIND_RANGE, KIND_STATE,
    OPRED_SLOW, Record, ZERO,
};

/// What a record does to the setpoint other than by a held key (othr_record_events' out-parameters).
#[derive(Clone, Copy, Default)]
struct Touches {
    /// Stop actions.
    stop: i32,
    /// Wheel steps.
    wheel: i32,
    /// The last wheel step's value.
    wheel_value: f32,
    /// Axis values.
    axis: i32,
    /// The last axis value.
    axis_value: f32,
    /// Throttle key and mode edges.
    edges: i32,
}

/// The record's touches of the setpoint (othr_record_events).
fn touches_count(record: Option<&Record>) -> Touches {
    let mut t = Touches::default();
    let Some(record) = record else {
        return t;
    };
    for e in record.events() {
        let f = f32::from_bits(e.value);
        let id = u32::from(e.id);
        if e.kind == KIND_ACTION && id == ids::proposed::ACTION_STOP {
            t.stop += 1;
        } else if e.kind == KIND_RANGE
            && id == ids::proposed::RANGE_MOUSEWHEEL
            && f.is_finite()
            && f64::from(f).abs() >= ZERO
        {
            t.wheel += 1;
            t.wheel_value = f;
        } else if e.kind == KIND_RANGE && id == ids::proposed::RANGE_THROTTLE && f.is_finite() {
            t.axis += 1;
            t.axis_value = f;
        } else if e.kind == KIND_STATE
            && (id == ids::proposed::STATE_ACCELERATE
                || id == ids::proposed::STATE_DECELERATE
                || id == ids::proposed::STATE_FULL_FORWARD
                || id == ids::proposed::STATE_FULL_REVERSE
                || id == ids::proposed::STATE_BOOST
                || id == input::proposed::STATE_INVERT_THROTTLE
                || id == ids::proposed::STATE_MATCH_SPEED)
        {
            t.edges += 1;
        }
    }
    t
}

/// The setpoint lies inside the bank's range, away from its ends (othr_inside).
fn inside(s: f64, b: &Bank) -> bool {
    s > f64::from(b.lo) + ZERO && s < f64::from(b.hi) - ZERO
}

/// The key held: accelerate 1, decelerate -1, both or none 0.
pub fn key_held(held: &Held) -> i32 {
    i32::from(held_state(held, ids::proposed::STATE_ACCELERATE))
        - i32::from(held_state(held, ids::proposed::STATE_DECELERATE))
}

/// Learns from tick `t`: the bank after it `b`, the held controls before and after it (othr_learn).
pub fn learn(slot: u32, t: u64, b: &Bank, before: &Held, after: &Held) {
    if STATE.model.prev_valid.get() == 0 || STATE.model.prev_tick.get().wrapping_add(1) != t {
        return;
    }
    let p = STATE.model.prev.get();
    if abstain(&p) != ABSTAINS || abstain(b) != ABSTAINS {
        return;
    }
    let mut record = Record::ZEROED;
    let have = c_api::record_applied_into(slot, t, &mut record);
    let touched = touches_count(have.then_some(&record));
    let (stop, wheel, axis, edges) = (touched.stop, touched.wheel, touched.axis, touched.edges);
    let s0 = f64::from(p.s);
    let s1 = f64::from(b.s);
    let delta = s1 - s0;
    let dt = tick_dt();
    let key0 = key_held(before);
    let key1 = key_held(after);
    let full = held_state(before, ids::proposed::STATE_FULL_FORWARD)
        || held_state(after, ids::proposed::STATE_FULL_FORWARD);
    let clean = s0.abs() >= ZERO
        && s1.abs() >= ZERO
        && sign(s0) == sign(s1)
        && inside(s0, &p)
        && inside(s1, b)
        && !(b.hold_until > 0.0 && p.hold_until == b.hold_until && delta == 0.0);
    let mut fits = STATE.model.fits.get();
    // A held key, no edge and no other input this tick.
    if key0 != 0 && key0 == key1 && !full && stop == 0 && wheel == 0 && axis == 0 && edges == 0 && clean {
        let x = key_features(f64::from(p.m), s0);
        let fit = if key0 > 0 { FIT_UP } else { FIT_DOWN };
        fits_compute::learn(&mut fits[fit], 4, &x, delta / f64::from(key0), delta);
    }
    // One wheel step, no key.
    if wheel == 1 && key0 == 0 && key1 == 0 && !full && stop == 0 && axis == 0 && edges == 0 && clean {
        let x = wheel_features(s0);
        fits_compute::learn(&mut fits[FIT_WHEEL], 3, &x, delta / f64::from(touched.wheel_value), delta);
    }
    // The axis, alone.
    if axis == 1 && key0 == 0 && key1 == 0 && !full && stop == 0 && wheel == 0 && edges == 0 && inside(s1, b)
    {
        let x = axis_features(f64::from(touched.axis_value));
        fits_compute::learn(&mut fits[FIT_AXIS], 2, &x, s1, delta);
    }
    STATE.model.fits.set(fits);
    // vfunc33's place: in a key ramp desired is level with the setpoint (after the key step) or a step behind
    // (before).
    if key0 != 0 && key0 == key1 && stop == 0 && wheel == 0 && axis == 0 && edges == 0 && delta.abs() > 1e-6 {
        if (f64::from(b.desired) - s1).abs() < 1e-7 {
            STATE.model.order.bump_at(0);
        } else if (f64::from(b.desired) - s0).abs() < 1e-7 {
            STATE.model.order.bump_at(1);
        }
    }
    // The smoothing rule against the bank.
    {
        let e = f64::from(b.smoothed)
            - smoothed(f64::from(p.smoothed), f64::from(b.desired), f64::from(b.up), f64::from(b.down), dt);
        let err = STATE.model.smooth_err.get();
        STATE.model.smooth_err.set(err + OPRED_SLOW * (e * e - err));
        STATE.model.smooth_samples.bump();
    }
    // The end-to-end step of the motion path (the HUD's run from T-1) against the bank.
    {
        let now = now();
        let mut q = run_start(&p, before, if now > 0.0 { now - dt } else { 0.0 });
        tick(&mut q, have.then_some(&record), dt, order_b());
        let e = f64::from(b.smoothed) - q.smoothed;
        let err = STATE.model.motion_err.get();
        STATE.model.motion_err.set(err + OPRED_SLOW * (e * e - err));
        STATE.model.motion_samples.bump();
    }
}
