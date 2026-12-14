//! Step slot 6: replays of earlier steps' states, and the path flown ahead from the commands the predictor
//! expects (C: osolv_chain, osolv_replay, osolv_limit, osolv_scheme, osolv_autoroll, osolv_predict).
use x4::data::motion_solver::proposed as solver;
use x4::math::{atan2, fabs, isfinite};

use super::c_api;
use super::call_latch::{between, deltas, post, posts, ring_of, work};
use super::clock_compute::{DT_WORD, clock, f64_word};
use super::deltas_compute::put_words;
use super::state::STATE;
use super::step_compute::{step, wanted, wish};
use super::types::{CHANNEL_OF_AXIS, CLASS_ALL, CLASS_OTHER, CLASS_WANTED, KIND_REAL, Pose, SolverState};

/// The state at `from` is kept and everything X4 put in up to `to` is recorded (C's osolv_chain).
pub fn chain(from: u64, to: u64) -> bool {
    let notes = STATE.records.notes.get();
    let (a, b) = (notes[ring_of(from)], notes[ring_of(to)]);
    if post(from).is_none() || post(to).is_none() || a.block != b.block {
        return false;
    }
    (from + 1..=to).all(|t| between(t).is_some())
}

/// The recorded words of step `t`'s delta of the given classes into the work state.
fn put_into_work(t: usize, classes: u32) {
    work().with_mut(|w| deltas().with_mut(|d| put_words(&mut w[0], &d[t], classes)));
}

/// The work state from the state after step `from`, flown to `to`: 'real' with everything X4 put in, 'want'
/// with only the wanted velocities, the clock and the rest as at `from` (C's osolv_replay).
pub fn replay(from: u64, to: u64, kind: usize) -> bool {
    let start = post(from).expect("osolv_post(from)");
    work().with_mut(|w| posts().with_mut(|p| w[0] = p[start]));
    let held = between(from);
    for t in from + 1..=to {
        let d = between(t).expect("osolv_between(t)");
        if kind == KIND_REAL {
            put_into_work(d, CLASS_ALL);
        } else {
            if let Some(held) = held {
                put_into_work(held, 1 << CLASS_OTHER);
            }
            if !work().with_mut(|w| clock(&mut w[0])) {
                STATE.counters.bad.bump();
                return false;
            }
            put_into_work(d, 1 << CLASS_WANTED);
            // as X4 does before every call
            work().with_mut(|w| w[0].acceleration = [0; 4]);
        }
        if !step() {
            return false;
        }
    }
    true
}

/// A float of the block at a byte offset (4-aligned).
fn f32_at(s: &SolverState, offset: usize) -> f32 {
    f32::from_bits((s.words[offset / 8] >> (8 * (offset % 8))) as u32)
}

/// Set an int of the block at a byte offset (4-aligned).
fn set_i32_at(s: &mut SolverState, offset: usize, value: i32) {
    let shift = 8 * (offset % 8);
    let word = &mut s.words[offset / 8];
    *word = (*word & !(u64::from(u32::MAX) << shift)) | (u64::from(value as u32) << shift);
}

/// The block's limit of an axis as X4 last set it (0xd94700): back or ahead for the linear ones, the turn rate
/// for the others; 0 when not finite (C's osolv_limit).
pub fn limit(s: &SolverState, axis: u32, back: bool) -> f64 {
    let offset = if axis < 3 {
        solver::LIMITS + if back { 0 } else { 12 } + 4 * axis as usize
    } else {
        solver::LIMITS_TURN + 4 * (axis - 3) as usize
    };
    let l = f32_at(s, offset);
    if isfinite(f64::from(l)) { fabs(f64::from(l)) } else { 0.0 }
}

/// X4's control scheme with assist: a channel times the limit of its direction (C's osolv_scheme).
pub fn scheme(s: &SolverState, axis: u32, u: &[f64; 7]) -> f64 {
    let c = u[CHANNEL_OF_AXIS[axis as usize]];
    c * limit(s, axis, c < 0.0)
}

/// X4's autoroll mode before a call (0xd94700, 0xd9bdd0): 0 off; 2 rolling upright while nobody rolls, banked,
/// the nose within 67.5 degrees of level; else 1; from the pose the last call left (C's osolv_autoroll).
pub fn autoroll(s: &mut SolverState, roll: f64) {
    let mode = (s.words[solver::AUTOROLL_MODE / 8] >> (8 * (solver::AUTOROLL_MODE % 8))) as u32 as i32;
    if mode != 1 && mode != 2 {
        return;
    }
    let mode = if fabs(roll) < 1e-4
        && fabs(atan2(-f64::from(s.pose[5]), f64::from(s.pose[9]))) > 1e-4
        && fabs(f64::from(s.pose[13])) < 0.9238795
    {
        2
    } else {
        1
    };
    set_i32_at(s, solver::AUTOROLL_MODE, mode);
}

/// The path tick+1..tick+steps from the block after X4's call of `tick`: wanted velocities by the scheme from
/// u[k] plus what X4 wanted beside it, the rest as at tick, each step as long as it will be (C's osolv_predict).
pub fn predict(tick: u64, steps: usize, u_now: &[f64; 7], u: &[[f64; 7]], path: &mut [Pose]) -> bool {
    let Some(base) = post(tick) else {
        return false;
    };
    let posts = posts();
    let mut beside = [0.0f64; 6];
    let dt_here = posts.with_mut(|p| {
        for (i, b) in beside.iter_mut().enumerate() {
            *b = wanted(&p[base], i as u32) - scheme(&p[base], i as u32, u_now);
        }
        f64_word(&p[base], DT_WORD)
    });
    work().with_mut(|w| posts.with_mut(|p| w[0] = p[base]));
    let held = between(tick);
    let dt_then = c_api::gate_tick_dt_at(tick);
    for k in 0..steps {
        let dt_next = c_api::gate_tick_dt_at(tick + 1 + k as u64);
        if let Some(held) = held {
            put_into_work(held, 1 << CLASS_OTHER);
        }
        let d = if dt_next == dt_then { dt_here } else { dt_here * (dt_next / dt_then) };
        let clocked = work().with_mut(|w| {
            w[0].words[DT_WORD] = d.to_bits();
            w[0].acceleration = [0; 4];
            autoroll(&mut w[0], u[k][2]);
            clock(&mut w[0])
        });
        if !clocked {
            STATE.counters.bad.bump();
            return false;
        }
        for i in 0..6u32 {
            let want = posts.with_mut(|p| scheme(&p[base], i, &u[k])) + beside[i as usize];
            if !wish(i, want) {
                return false;
            }
        }
        if !step() {
            return false;
        }
        let pose = work().with_mut(|w| w[0].pose);
        if !c_api::pose_from_bank(&pose, &mut path[k]) {
            return false;
        }
    }
    true
}
