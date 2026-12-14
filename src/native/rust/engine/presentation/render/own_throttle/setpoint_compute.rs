//! The setpoint: X4's throttle rules (the ramp 0xd88fe0, the handlers, the key step, vfunc33's smoothing) run with
//! the fitted step sizes through the records not yet applied. Every operation in C's order and width (the prove
//! pass compares `ramp`, `events_apply`, `smoothed`, `tick` and `predict` bit for bit).
use x4::data::{input, input_mapping as ids};

use super::abstain_resolve::abstain;
use super::bank_read::{bank_get, toggle};
use super::clock_read::{now, tick_dt};
use super::fits_compute::{axis_features, eval, key_features, ready, wheel_features};
use super::records_read::{held_at, held_state, record_pending};
use super::state::STATE;
use super::types::{
    ABSTAIN_READ, ABSTAINS, Bank, FIT_AXIS, FIT_DOWN, FIT_UP, FIT_WHEEL, Held, KIND_ACTION, KIND_RANGE,
    KIND_STATE, PATH_MAX, Record, Run, ZERO, ZERO_HOLD_S,
};

/// `x` within `lo..hi` (othr_clamp: C's comparisons, NaN passes through).
pub fn clamp(x: f64, lo: f64, hi: f64) -> f64 {
    if x < lo {
        lo
    } else if x > hi {
        hi
    } else {
        x
    }
}

/// -1, 0 or 1 (othr_sign).
pub fn sign(x: f64) -> i32 {
    if x > 0.0 {
        1
    } else if x < 0.0 {
        -1
    } else {
        0
    }
}

/// Whether vfunc33 runs between the handlers and X4's key step (counted from the key ramps; othr_order_b).
pub fn order_b() -> bool {
    let order = STATE.model.order.get();
    order[1] > order[0]
}

/// One step of 0xd88fe0: the hold at zero (while the direction stays), the crossing, the clamp (othr_ramp).
fn ramp(r: &mut Run, delta: f64, hold_zero: bool) {
    let dir = sign(delta);
    let last = sign(r.step);
    if dir != last {
        r.hold = 0.0;
    } else if r.hold > 1e-9 {
        r.step = delta;
        return;
    }
    let mut s = r.s;
    if hold_zero && s.abs() >= ZERO && sign(s) != sign(s + delta) {
        s = 0.0;
        r.hold = ZERO_HOLD_S;
    } else {
        s += delta;
    }
    s = clamp(s, r.lo, r.hi);
    if s.abs() < ZERO {
        s = clamp(0.0, r.lo, r.hi);
    }
    r.s = s;
    r.step = delta;
}

/// The events of one record in order, as X4's handlers take them (othr_events).
fn events_apply(r: &mut Run, record: Option<&Record>) {
    let Some(record) = record else {
        return;
    };
    let fits = STATE.model.fits.get();
    for e in record.events() {
        let f = f32::from_bits(e.value);
        let id = u32::from(e.id);
        if e.kind == KIND_ACTION && id == ids::proposed::ACTION_STOP {
            r.s = clamp(0.0, r.lo, r.hi);
            r.boost_on = 0;
        } else if e.kind == KIND_STATE {
            let on = u8::from(e.value != 0);
            if id == ids::proposed::STATE_ACCELERATE || id == ids::proposed::STATE_DECELERATE {
                if on != 0 {
                    r.m = r.s; // 0xd872e5: the ramp base at the press
                } else {
                    r.hold = 0.0; // 0xd8732d: the release ends a hold (the throttle axis at rest)
                }
                if id == ids::proposed::STATE_ACCELERATE {
                    r.acc = on;
                } else {
                    r.dec = on;
                }
            } else if id == ids::proposed::STATE_FULL_FORWARD {
                if on != 0 && r.full_forward == 0 {
                    r.s = clamp(1.0, r.lo, r.hi);
                    r.full_forward = 1;
                } else if on == 0 && r.full_forward != 0 {
                    r.s = clamp(0.0, r.lo, r.hi);
                    r.full_forward = 0;
                }
            } else if id == ids::proposed::STATE_BOOST {
                let want = if r.toggle != 0 {
                    if on != 0 { u8::from(r.boost_on == 0) } else { r.boost_on }
                } else {
                    on
                };
                if want != 0 && r.boost_on == 0 {
                    r.s = clamp(1.0, r.lo, r.hi); // 0xd878f7
                }
                r.boost_on = want;
            } else if id == ids::proposed::STATE_FULL_REVERSE
                || id == input::proposed::STATE_INVERT_THROTTLE
                || id == ids::proposed::STATE_MATCH_SPEED
            {
                r.partial = r.partial.wrapping_add(1);
            }
        } else if e.kind == KIND_RANGE
            && id == ids::proposed::RANGE_MOUSEWHEEL
            && f.is_finite()
            && f64::from(f).abs() >= ZERO
        {
            if ready(&fits[FIT_WHEEL]) {
                let x = wheel_features(r.s);
                r.m = r.s;
                ramp(r, f64::from(f) * eval(&fits[FIT_WHEEL], &x), true);
            } else {
                r.partial = r.partial.wrapping_add(1);
            }
        } else if e.kind == KIND_RANGE && id == ids::proposed::RANGE_THROTTLE && f.is_finite() {
            if ready(&fits[FIT_AXIS]) {
                let x = axis_features(f64::from(f));
                r.s = clamp(eval(&fits[FIT_AXIS], &x), r.lo, r.hi);
            } else {
                r.partial = r.partial.wrapping_add(1);
            }
        }
    }
}

/// The tick's key step (0xd95180 at 0xd954e7; othr_key).
fn key_step(r: &mut Run) {
    let key = i32::from(r.acc) - i32::from(r.dec);
    if key != 0 {
        let fit = STATE.model.fits.at(if key > 0 { FIT_UP } else { FIT_DOWN });
        if ready(&fit) {
            let x = key_features(r.m, r.s);
            ramp(r, f64::from(key) * eval(&fit, &x), true);
        } else {
            r.partial = r.partial.wrapping_add(1);
        }
    }
}

/// vfunc33's smoothing towards the desired throttle at the rates per second (0xd98251; othr_smoothed).
pub fn smoothed(smoothed: f64, desired: f64, up: f64, down: f64, dt: f64) -> f64 {
    let d = desired - smoothed;
    if d.abs() < ZERO {
        return desired;
    }
    smoothed
        + if d > 0.0 {
            if d < up * dt { d } else { up * dt }
        } else if d > -down * dt {
            d
        } else {
            -down * dt
        }
}

/// One tick: the hold's clock, the handlers, vfunc33 (before the key step or after it), the key step (othr_tick).
pub fn tick(r: &mut Run, record: Option<&Record>, dt: f64, order_b: bool) {
    if r.hold > 0.0 {
        r.hold = if r.hold > dt { r.hold - dt } else { 0.0 };
    }
    events_apply(r, record);
    if order_b {
        r.desired = r.s;
        r.smoothed = smoothed(r.smoothed, r.desired, r.up, r.down, dt);
        key_step(r);
    } else {
        key_step(r);
        r.desired = r.s;
        r.smoothed = smoothed(r.smoothed, r.desired, r.up, r.down, dt);
    }
}

/// A run from the bank, the held controls and the game time (othr_run_start).
pub fn run_start(b: &Bank, held: &Held, now: f64) -> Run {
    Run {
        s: f64::from(b.s),
        lo: f64::from(b.lo),
        hi: f64::from(b.hi),
        m: f64::from(b.m),
        step: f64::from(b.step),
        smoothed: f64::from(b.smoothed),
        up: f64::from(b.up),
        down: f64::from(b.down),
        desired: f64::from(b.desired),
        hold: if now > 0.0 && b.hold_until > now { b.hold_until - now } else { 0.0 },
        acc: u8::from(held_state(held, ids::proposed::STATE_ACCELERATE)),
        dec: u8::from(held_state(held, ids::proposed::STATE_DECELERATE)),
        full_forward: u8::from(held_state(held, ids::proposed::STATE_FULL_FORWARD)),
        boost_on: u8::from(held_state(held, ids::proposed::STATE_BOOST)),
        toggle: u8::from(toggle()),
        partial: 0,
    }
}

/// The setpoint at the end of T+n into `s_out` and the smoothed throttle at T+1..T+n into `path`; ABSTAINS when the
/// setpoint drives the targeted speed now, else the abstain cause and no path (othr_predict).
pub fn predict(
    slot: u32,
    t: u64,
    n: u32,
    b: &mut Bank,
    s_out: &mut f64,
    mut path: Option<&mut [f64]>,
    partial: &mut u32,
) -> u32 {
    *partial = 0;
    if !bank_get(slot, b) {
        return ABSTAIN_READ;
    }
    *s_out = f64::from(b.s);
    let why = abstain(b);
    if why != ABSTAINS {
        return why;
    }
    let held = held_at(slot, t);
    let mut r = run_start(b, &held, now());
    let dt = tick_dt();
    let order_b = order_b();
    let mut k = 0u32;
    while k < n && k < PATH_MAX {
        let mut record = Record::ZEROED;
        let have = record_pending(slot, t.wrapping_add(1).wrapping_add(u64::from(k)), t, &mut record);
        tick(&mut r, have.then_some(&record), dt, order_b);
        if let Some(path) = path.as_deref_mut() {
            path[k as usize] = r.smoothed;
        }
        k += 1;
    }
    *s_out = r.s;
    // the setpoint at the end of T+n: vfunc13's answer then, or (vfunc33 before the key step) a tick later
    *partial = r.partial;
    ABSTAINS
}
