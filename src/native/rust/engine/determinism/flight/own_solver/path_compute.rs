//! The drawn path the own-ship predictor asks for (opred_solver_path): from the solver's replay, laid from the
//! drawn pose where X4 flies the ship in another object's space, or from the turn rates when flight assist is off
//! (C: osolv_pushed, osolv_unassisted, osolv_free_path, osolv_path).
// C's NaN-refusing tests and its index loops kept as written.
#![allow(clippy::neg_cmp_op_on_partial_ord, clippy::needless_range_loop)]
use x4::data::{motion_solver, player_controller};
use x4::math::{fabs, fabsf, isfinite, sqrt};

use super::c_api;
use super::call_latch::{between, controller, deltas, post, posts, ring_of};
use super::clock_compute::now_us;
use super::drive_read::drive;
use super::replay_compute::predict;
use super::state::STATE;
use super::types::{CHANNEL_OF_AXIS, Pose};

/// A pose that does not move from the step before (m).
const SAME_P: f64 = 0.02;
/// A turn that does not move from the step before (rad).
const SAME_A: f64 = 2e-4;
/// A pose X4 moved this far itself is somewhere else (m).
const MOVED: f64 = 5.0;
/// The most another object's own motion may add (m/s).
const DRIFT: f64 = 500.0;
/// ... and turn (rad/s).
const DRIFT_TURN: f64 = 0.2;
/// Less is the rounding of the poses (m/s in a step).
const THRUST_MIN: f64 = 0.3;
/// More is a contact (m/s in a step).
const THRUST_MAX: f64 = 20.0;

/// Something else pushed the ship in each of the last three steps (C's osolv_pushed).
fn pushed(tick: u64) -> bool {
    for t in tick.wrapping_sub(2)..=tick {
        let Some(d) = between(t) else {
            return false;
        };
        let (v, w) = deltas().with_mut(|dl| (dl[d].foreign_v, dl[d].foreign_w));
        if !(v > 0.05 || w > 0.005) {
            return false;
        }
    }
    true
}

/// Flight without assist, by hand, outside a highway (C's osolv_unassisted).
fn unassisted(c: x4::Address) -> bool {
    let k = c_api::stats_slot();
    if c.is_null() || drive(c) & !7 != 0 {
        return false;
    }
    (if k == 1 { c_api::pnat_assist_of(c) } else { c_api::pslot_assist(k) }) == 0
}

/// The commands of step k of a path: the one held now before the first.
fn command<'a>(k: usize, u_now: &'a [f64; 7], u: &'a [[f64; 7]]) -> &'a [f64; 7] {
    if k != 0 { &u[k - 1] } else { u_now }
}

/// The request of the predictor: what it hands the solver for a path.
pub struct Ask<'a> {
    /// The step of the path's start.
    pub tick: u64,
    /// The commands held now.
    pub u_now: &'a [f64; 7],
    /// The commands of each step after.
    pub u: &'a [[f64; 7]],
    /// The drawn pose.
    pub at: &'a Pose,
    /// The drawn body rates (C may pass none).
    pub rates: Option<&'a [f64; 6]>,
    /// The step before's path, continued.
    pub again: bool,
}

/// The path without assist from the turn rates of the block's limits, the drawn pose and its body rates, with the
/// thrust of the last step kept (C's osolv_free_path).
pub fn free_path(c: x4::Address, ask: &Ask, path: &mut [Pose]) -> bool {
    let tick = ask.tick;
    if c.is_null() {
        return false;
    }
    let Some(rates) = ask.rates else {
        return false;
    };
    let Some(turns) =
        c.offset(player_controller::MOTION_SOLVER + motion_solver::proposed::TURNS).read::<[f32; 12]>()
    else {
        return false;
    };
    for turn in turns {
        if !isfinite(f64::from(turn)) || !(fabsf(turn) > 1e-3f32) || fabsf(turn) > 100.0f32 {
            return false;
        }
    }
    let mut back = [0.0f64; 3];
    for i in 0..3 {
        back[i] = -rates[3 + i] * c_api::gate_tick_dt_at(tick);
    }
    let mut from = [0.0f64; 9];
    c_api::predict_exp(&back, &mut from);
    let mut r = [0.0f64; 9];
    c_api::predict_mul(&from, &ask.at.r, &mut r); // the step before's turn: predict_advance undone
    let (mut big_w, mut b, mut w) = ([0.0f64; 3], [0.0f64; 3], [0.0f64; 3]);
    for i in 0..3 {
        for a in 0..3 {
            big_w[i] += rates[a] * r[3 * a + i];
        }
        w[i] = rates[3 + i];
    }
    let last = tick.wrapping_sub(1);
    let free = STATE.records.free.get();
    if free[ring_of(last)].tick == last {
        let mut d = [0.0f64; 3];
        for i in 0..3 {
            d[i] = big_w[i] - free[ring_of(last)].w[i];
        }
        let n = sqrt(c_api::predict_dot3(&d, &d));
        if n > THRUST_MIN && n < THRUST_MAX {
            for a in 0..3 {
                b[a] = c_api::predict_dot3(&d, &ask.at.r[3 * a..3 * a + 3]);
            }
        }
    }
    if !ask.again {
        let mut free = free;
        free[ring_of(tick)].tick = tick;
        free[ring_of(tick)].w = big_w;
        STATE.records.free.set(free);
    }
    let mut to = *ask.at;
    for (k, out) in path.iter_mut().enumerate() {
        let cmd = command(k, ask.u_now, ask.u);
        let dt = c_api::gate_tick_dt_at(tick + 1 + k as u64);
        let mut v = [0.0f64; 6];
        for a in 0..3 {
            let ch = cmd[CHANNEL_OF_AXIS[3 + a]];
            let want = ch * fabs(f64::from(turns[if ch < 0.0 { 0 } else { 3 } + a]));
            let mut d = want - w[a];
            let top = fabs(f64::from(turns[if d < 0.0 { 6 } else { 9 } + a])) * dt;
            if d > top {
                d = top;
            }
            if d < -top {
                d = -top;
            }
            w[a] += d;
            v[3 + a] = w[a];
        }
        for i in 0..3 {
            for a in 0..3 {
                big_w[i] += b[a] * to.r[3 * a + i];
            }
        }
        for a in 0..3 {
            v[a] = c_api::predict_dot3(&big_w, &to.r[3 * a..3 * a + 3]);
        }
        c_api::predict_advance(&mut to, &v, dt);
        *out = to;
    }
    if !ask.again {
        STATE.counters.frees.bump();
    }
    true
}

/// This step's path for the predictor, or the step before's continued; laid from the drawn pose where X4 flies
/// the ship in another object's space; none when placed elsewhere or pushed (C's osolv_path).
pub fn path(ask: &Ask, path: &mut [Pose]) -> bool {
    let started = now_us();
    let (tick, again, steps) = (ask.tick, ask.again, path.len());
    let issued = c_api::stats_issued();
    let switches = &STATE.switches;
    let mut drift = [0.0f64; 6];
    if !switches.armed.is_set()
        || !switches.draws.is_set()
        || switches.off.is_set()
        || switches.failed.is_set()
        || steps == 0
        || steps > c_api::opred_horizon_max() as usize + 1
        || tick < 4
        || tick != (if again { issued.wrapping_sub(1) } else { issued })
    {
        return false;
    }
    let free = STATE.records.free.get();
    if if again { free[ring_of(tick)].tick == tick } else { post(tick).is_none() && unassisted(controller()) }
    {
        return free_path(controller(), ask, path);
    }
    let left = again && free[ring_of(issued)].tick == issued; // the assist went off in this step
    let (post_now, before) = (post(tick), post(tick.wrapping_sub(1)));
    let mut here = super::types::NO_POSE;
    let Some(post_now) = post_now else {
        return false;
    };
    if (!left && post(issued).is_none())
        || !c_api::pose_from_bank(&posts().with_mut(|p| p[post_now].pose), &mut here)
    {
        return false;
    }
    if pushed(issued) {
        STATE.counters.pushes.bump();
        return false;
    }
    if again && !left {
        let Some(d) = between(tick + 1) else {
            return false;
        };
        if !(deltas().with_mut(|dl| dl[d].foreign_p) <= MOVED) {
            return false;
        }
    }
    let same = c_api::predict_distance(&here, ask.at) <= SAME_P
        && c_api::predict_angle(&here.r, &ask.at.r) <= SAME_A;
    if !same && !lay_drift(ask, &here, before, &mut drift) {
        STATE.counters.apart.bump();
        return false;
    }
    if !predict(tick, steps, ask.u_now, ask.u, path) {
        return false;
    }
    if !same {
        let (mut from, mut to) = (here, *ask.at);
        for k in path.iter_mut() {
            let mut v = [0.0f64; 6];
            c_api::predict_rates(&from, k, c_api::predict_dt(), &mut v);
            from = *k;
            for i in 0..6 {
                v[i] += drift[i];
            }
            c_api::predict_advance(&mut to, &v, c_api::predict_dt());
            *k = to;
        }
        STATE.counters.laid.bump();
    }
    if again {
        STATE.counters.continued.bump()
    } else {
        STATE.counters.drawn.bump()
    }
    let us = now_us() - started;
    let timing = &STATE.timing;
    timing.draw_us.set(if again { timing.draw_us.get() + us } else { us });
    if again {
        timing.draw_sum.set(timing.draw_sum.get() + timing.draw_us.get());
        if timing.draw_us.get() > timing.draw_max.get() {
            timing.draw_max.set(timing.draw_us.get());
        }
    }
    true
}

/// Where the solver's pose is another than the drawn one: the drawn ship's own motion beside the solver's (the
/// rates of its last step against the drawn rates). False: the ship was placed elsewhere.
fn lay_drift(ask: &Ask, here: &Pose, before: Option<usize>, drift: &mut [f64; 6]) -> bool {
    let Some(d) = between(ask.tick) else {
        return false;
    };
    let Some(before) = before else {
        return false;
    };
    if !(deltas().with_mut(|dl| dl[d].foreign_p) <= MOVED) {
        return false;
    }
    let Some(rates) = ask.rates else {
        return false;
    };
    let mut last = super::types::NO_POSE;
    if !c_api::pose_from_bank(&posts().with_mut(|p| p[before].pose), &mut last) {
        return false;
    }
    c_api::predict_rates(&last, here, c_api::predict_dt(), drift);
    for i in 0..6 {
        drift[i] = rates[i] - drift[i];
    }
    sqrt(c_api::predict_dot3(&drift[..3], &drift[..3])) <= DRIFT
        && sqrt(c_api::predict_dot3(&drift[3..], &drift[3..])) <= DRIFT_TURN
}
