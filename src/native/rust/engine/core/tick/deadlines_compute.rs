//! Pacing as pure deadline math in the performance counter's unit (C's gate_pace_slip, gate_pace_deadline,
//! gate_pace_peek): step k of an origin is due at origin + k * freq / hz.
use core::ffi::c_uint;

use super::types::{PACE_CATCHUP_MS, PACE_SLIP_CUSHION_US, PaceState};

/// The counter ticks of the catch-up limit.
fn catchup(freq: i64) -> i64 {
    freq.wrapping_mul(PACE_CATCHUP_MS) / 1000
}

/// When step `step` of the origin is due.
fn due(pace: &PaceState, step: u64, freq: i64, hz: c_uint) -> i64 {
    pace.origin.wrapping_add((step as i64).wrapping_mul(freq) / i64::from(hz))
}

/// Inputs held after the next deadline move the origin once by the lateness plus a cushion (the clock takes
/// their phase); true when it moved.
pub fn slip(pace: &mut PaceState, inputs_at: i64, freq: i64, hz: c_uint) -> bool {
    if pace.origin == 0 || inputs_at == 0 || hz == 0 {
        return false;
    }
    let deadline = due(pace, pace.count.wrapping_add(1), freq, hz);
    if inputs_at <= deadline || inputs_at.wrapping_sub(deadline) > catchup(freq) {
        return false;
    }
    let slip =
        inputs_at.wrapping_sub(deadline).wrapping_add(freq.wrapping_mul(PACE_SLIP_CUSHION_US) / 1_000_000);
    pace.origin = pace.origin.wrapping_add(slip);
    pace.slips = pace.slips.wrapping_add(1);
    pace.slipped = pace.slipped.wrapping_add(slip);
    if pace.debt_on != 0 {
        if pace.debt != 0 {
            pace.debt = 0;
            pace.debt_dropped = pace.debt_dropped.wrapping_add(1);
        } else {
            pace.debt = inputs_at.wrapping_sub(deadline);
            pace.debt_made = pace.debt_made.wrapping_add(1);
        }
    }
    true
}

/// The time to hold until, or 0: the first frame sets the origin; a frame past the catch-up limit sets it
/// again.
pub fn deadline(pace: &mut PaceState, now: i64, freq: i64, hz: c_uint) -> i64 {
    if pace.origin == 0 {
        pace.origin = now;
        pace.count = 0;
        pace.debt = 0;
        return 0;
    }
    pace.count = pace.count.wrapping_add(1);
    let deadline = due(pace, pace.count, freq, hz);
    if now.wrapping_sub(deadline) > catchup(freq) {
        pace.origin = now;
        pace.count = 0;
        pace.debt = 0;
        pace.rebases = pace.rebases.wrapping_add(1);
        return 0;
    }
    if now >= deadline {
        return 0;
    }
    let pay = pace.debt.max(0).min(deadline.wrapping_sub(now));
    if pay > 0 {
        pace.origin = pace.origin.wrapping_sub(pay);
        pace.debt -= pay;
        pace.debt_paid = pace.debt_paid.wrapping_add(pay);
        pace.debt_steps = pace.debt_steps.wrapping_add(1);
    }
    let until = deadline.wrapping_sub(pay);
    if now >= until {
        return 0;
    }
    pace.holds = pace.holds.wrapping_add(1);
    until
}

/// The deadline the next `deadline` call would hold until, without taking it; 0 when it holds nothing.
pub fn peek(pace: &PaceState, now: i64, freq: i64, hz: c_uint) -> i64 {
    if pace.origin == 0 || hz == 0 {
        return 0;
    }
    let deadline = due(pace, pace.count.wrapping_add(1), freq, hz);
    if now.wrapping_sub(deadline) > catchup(freq) {
        return 0;
    }
    if pace.debt > 0 && deadline > now {
        return deadline.wrapping_sub(pace.debt.min(deadline.wrapping_sub(now)));
    }
    deadline
}

/// A second slip resets the unpaid part of the first delay.
#[test]
fn a_second_slip_discards_open_debt() {
    let mut pace = PaceState { debt_on: 1, ..PaceState::default() };
    let freq = 3000000;
    assert_eq!(deadline(&mut pace, 5000, freq, 30), 0);
    assert!(slip(&mut pace, 135000, freq, 30));
    assert_eq!(pace.debt, 30000);
    assert_eq!(peek(&pace, 135000, freq, 30), 135000);
    assert_eq!(deadline(&mut pace, 135000, freq, 30), 0);
    assert_eq!((pace.debt, pace.debt_paid, pace.holds), (24000, 6000, 0));
    assert!(slip(&mut pace, 240000, freq, 30));
    assert_eq!((pace.debt, pace.debt_dropped), (0, 1));
}
