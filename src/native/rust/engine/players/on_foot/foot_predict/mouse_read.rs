//! The mouse since the step (C's foot_predict/mouse.h): X4's raw counters, judged against the next record.
use x4::data::input::proposed::{RANGE_MOUSELOOK_PITCH, RANGE_MOUSELOOK_YAW};
use x4::math::fabs;

use super::c_api;
use super::model_compute::{fit_add, fit_gain, fit_unexplained};
use super::records_decode::fold;
use super::state::STATE;
use super::types::{Bank, Fit, Input, RAW_MIN, Record};
use x4::data::input_object::proposed::{RAW_MOUSE_COUNTS, RAW_MOUSE_SEEN};
use x4::data::xin_base::proposed::MOUSE_INPUT_SWITCH;

/// X4's raw mouse counters and sensitivities (a test's stand-in when set); false when not readable or not sane.
pub fn raw_read(c: &mut [i32; 2], sens: &mut [f32; 2]) -> bool {
    if let Some(test) = STATE.raw_test.get() {
        return c_api::raw_test_call(test, c, sens) != 0;
    }
    let input = c_api::input();
    let mut look = 0u8;
    let mut seen = 0u8;
    !input.is_null()
        && input.offset(MOUSE_INPUT_SWITCH).read_slice(core::slice::from_mut(&mut look))
        && look != 0
        && input.offset(RAW_MOUSE_SEEN).read_slice(core::slice::from_mut(&mut seen))
        && seen != 0
        && input.offset(RAW_MOUSE_COUNTS).read_slice(c)
        && c[0].unsigned_abs() < 20000
        && c[1].unsigned_abs() < 20000
        && c_api::sensitivity(input, RANGE_MOUSELOOK_YAW as i32, &mut sens[0]) != 0
        && c_api::sensitivity(input, RANGE_MOUSELOOK_PITCH as i32, &mut sens[1]) != 0
        && sens[0].is_finite()
        && sens[1].is_finite()
        && sens[0] > 0.0
        && sens[1] > 0.0
}

/// An axis's counters are the next record's: 1, with the sign changed: -1, not shown to be: 0.
pub fn raw_sign(axis: usize) -> i32 {
    let yes = STATE.raw_yes.at(axis);
    let against = STATE.raw_against.at(axis);
    let none = STATE.raw_none.at(axis);
    if yes >= 3.0 && yes > 4.0 * (against + none) {
        1
    } else if against >= 3.0 && against > 4.0 * (yes + none) {
        -1
    } else {
        0
    }
}

/// Step n, its record captured: the counters as the last frame before it saw them, against that record.
pub fn raw_judge(slot: u32, n: u64) {
    let mut r = Record::ZERO;
    if !STATE.raw_ok.is_set()
        || STATE.raw_tick.get().wrapping_add(1) != n
        || c_api::record_pending(slot, 1, n.wrapping_add(c_api::pilot_delay() as u64), &mut r) == 0
    {
        return;
    }
    let mut bank = Bank::ZERO;
    let mut input = Input::ZERO;
    fold(&mut bank, Some(&r), n, &mut input);
    for axis in 0..2 {
        let raw = STATE.raw.at(axis);
        if raw.unsigned_abs() < RAW_MIN as u32 {
            continue;
        }
        let want = raw as f64 * STATE.sens.at(axis) as f64;
        let got = input.mouse[axis];
        let mut fit = STATE.raw_fit.at(axis);
        fit_add(&mut fit, want, got);
        STATE.raw_fit.set_at(axis, fit);
        STATE.raw_yes.set_at(axis, STATE.raw_yes.at(axis) * 0.97);
        STATE.raw_against.set_at(axis, STATE.raw_against.at(axis) * 0.97);
        STATE.raw_none.set_at(axis, STATE.raw_none.at(axis) * 0.97);
        let counter = if fabs(got) < 0.8 * fabs(want) {
            &STATE.raw_none
        } else if got * want > 0.0 {
            &STATE.raw_yes
        } else {
            &STATE.raw_against
        };
        counter.set_at(axis, counter.at(axis) + 1.0);
    }
}

/// Reject inconsistent counters and short or implausible fits before using the measured gain.
fn fitted(fit: &Fit, enabled: bool) -> f64 {
    let k = fit_gain(fit);
    if enabled && fit.n >= 8.0 && fit_unexplained(fit) <= 0.2 && (0.2..=1.0).contains(&fabs(k)) {
        k
    } else {
        0.0
    }
}

/// Measured counter scale while the walking clock draws the eye.
pub fn raw_scale(axis: usize) -> f64 {
    fitted(&STATE.raw_fit.at(axis), STATE.scale_on.is_set())
}

/// Use an established sign before falling back to a measured scale.
pub fn raw_k(axis: usize) -> f64 {
    let sign = raw_sign(axis);
    if sign != 0 { sign as f64 } else { raw_scale(axis) }
}

#[cfg(test)]
/// The record can carry less than one unit per count.
mod tests {
    use super::{Fit, fit_add, fitted};

    /// A steady signed fraction is useful only with enough samples and the feature armed.
    #[test]
    fn fitted_scale_needs_a_stable_history() {
        let mut fit = Fit::ZERO;
        for _ in 0..5 {
            fit_add(&mut fit, 10.0, -6.0);
        }
        assert_eq!(fitted(&fit, true), 0.0);
        for _ in 0..7 {
            fit_add(&mut fit, 10.0, -6.0);
        }
        assert!((fitted(&fit, true) + 0.6).abs() < 1e-9);
        assert_eq!(fitted(&fit, false), 0.0);
    }
}
