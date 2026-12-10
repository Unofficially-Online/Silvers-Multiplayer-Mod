//! One private step of the work state by X4's own solver, a wanted velocity asked of the block's controller,
//! and what X4 last wanted (C: osolv_step, osolv_wish, osolv_wanted, osolv_bits_equal).
// C's NaN-refusing test kept as written.
#![allow(clippy::neg_cmp_op_on_partial_ord)]
use x4::CText;
use x4::data::{motion_solver, player_controller, velocity_controller};
use x4::guard::{Filter, catch};
use x4::math::{fabs, isfinite};

use super::c_api;
use super::clock_compute::{DONE_WORD, STEP_WORD, TIME_WORD, f64_word};
use super::state::STATE;
use super::types::SolverState;

/// The work state (allocated at arm; C dereferences osolv_work).
fn work() -> x4::OwnTable<SolverState, 1> {
    STATE.records.work.get().expect("osolv_work")
}

/// A fault in a private call: nothing more is replayed.
fn fault() -> bool {
    STATE.switches.failed.set(true);
    STATE.stage.set(CText::of(c"fault"));
    false
}

/// One private step of the work state. False after a fault or for a block X4 would not leave (its loop runs on
/// the clock) (C's osolv_step).
pub fn step() -> bool {
    let work = work();
    let (step, time, done) = work
        .with_mut(|w| (f64_word(&w[0], STEP_WORD), f64_word(&w[0], TIME_WORD), f64_word(&w[0], DONE_WORD)));
    if STATE.switches.failed.is_set()
        || !(step > 1e-4)
        || !isfinite(time)
        || !isfinite(done)
        || time - done > 2.0
    {
        STATE.counters.bad.bump();
        return false;
    }
    let solve = STATE.test_solve.get().unwrap_or_else(|| motion_solver::function::SOLVE.as_c_fn());
    // No borrow of the work state while X4's solver writes it.
    match catch(Filter::Any, || c_api::solve_work(solve, work)) {
        Ok(_) => true,
        Err(_) => fault(),
    }
}

/// Ask the work block's velocity controller for `value` on an axis (0..2 linear x y z, 3..5 pitch yaw roll) with
/// X4's epsilon of that kind, as X4's controller does (C's osolv_wish).
pub fn wish(axis: u32, value: f64) -> bool {
    let mut epsilon = 0.0f32;
    if STATE.test_request.get().is_none() {
        let global = if axis < 3 {
            &player_controller::global::EPSILON_LINEAR_XY
        } else {
            &player_controller::global::EPSILON_ANGULAR
        };
        match x4::image::read_global::<f32>(global) {
            Some(e) => epsilon = e,
            None => return false,
        }
    }
    if !isfinite(value) || !isfinite(f64::from(epsilon)) || STATE.switches.failed.is_set() {
        return false;
    }
    let controller = if axis < 3 {
        motion_solver::proposed::LINEAR_CONTROLLER
    } else {
        motion_solver::proposed::ANGULAR_CONTROLLER
    };
    let request =
        STATE.test_request.get().unwrap_or_else(|| velocity_controller::function::REQUEST.as_c_fn());
    match catch(Filter::Any, || {
        c_api::request_work(request, work(), controller, value, (axis % 3) as i32, f64::from(epsilon))
    }) {
        Ok(()) => true,
        Err(_) => fault(),
    }
}

/// The wanted velocity of an axis as X4 last asked for it: the plain one over its gain (C's osolv_wanted).
pub fn wanted(s: &SolverState, axis: u32) -> f64 {
    let controller = if axis < 3 {
        motion_solver::proposed::LINEAR_CONTROLLER
    } else {
        motion_solver::proposed::ANGULAR_CONTROLLER
    };
    let lane = 8 * (axis % 3) as usize;
    let v = f64::from_bits(s.words[(controller + velocity_controller::WANTED_PLAIN + lane) / 8]);
    let g = f64::from_bits(s.words[(controller + velocity_controller::GAIN + lane) / 8]);
    if fabs(g) > 1e-9 { v / g } else { v }
}

/// Two poses' 16 floats bit for bit equal (C's osolv_bits_equal, a memcmp).
pub fn bits_equal(a: &[f32; 16], b: &[f32; 16]) -> bool {
    super::deltas_compute::bits(a) == super::deltas_compute::bits(b)
}
