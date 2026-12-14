//! The charge's rule: its duration drawn between X4's bounds by the tick and the slot (the same on every
//! client), the session's input delay in game seconds, the power some seconds into a charge, the drawn
//! frame's time.
#![allow(clippy::neg_cmp_op_on_partial_ord)] // C's `!(x > y)` keeps a NaN on the refusing side
use x4::data::{game_parameters, player};
use x4::{Address, image};

use super::c_api;
use super::state::STATE;
use super::types::{DRAW_BASIS, DRAW_BITS, DRAW_MIX_A, DRAW_MIX_B, DRAW_PRIME, DRAW_SHIFT};

/// X4's bounds of a charge's duration (min, max) from its game configuration; None when unreadable.
fn duration_bounds() -> Option<(f32, f32)> {
    let slot = image::address_in(c_api::base(), game_parameters::global::INSTANCE.rva);
    let configuration = Address::new(slot.read::<usize>()?);
    if configuration.is_null() {
        return None;
    }
    let low = configuration.offset(game_parameters::proposed::LRS_DURATION_MIN).read::<f32>()?;
    let high = configuration.offset(game_parameters::proposed::LRS_DURATION_MAX).read::<f32>()?;
    Some((low, high))
}

/// The draw's hash of the tick and the slot: every byte of the tick, then the slot, then a finishing mix that
/// lets the slot reach every bit.
fn draw_hash(k: u32, tick: u64) -> u64 {
    let mut h = DRAW_BASIS;
    for i in 0..8 {
        h ^= u64::from((tick >> (8 * i)) as u8);
        h = h.wrapping_mul(DRAW_PRIME);
    }
    h ^= u64::from(k);
    h = h.wrapping_mul(DRAW_PRIME);
    h ^= h >> 33;
    h = h.wrapping_mul(DRAW_MIX_A);
    h ^= h >> 33;
    h = h.wrapping_mul(DRAW_MIX_B);
    h ^= h >> 33;
    h
}

/// The duration of slot `k`'s charge pressed at `tick`: between X4's bounds (0 when they are unreadable or
/// wrong) (C: scl_duration).
pub fn duration(k: u32, tick: u64) -> f32 {
    let Some((low, high)) = duration_bounds() else {
        return 0.0;
    };
    if !(low > 0.0) || !(high >= low) {
        return 0.0;
    }
    let picked = (draw_hash(k, tick) >> DRAW_SHIFT) & ((1u64 << DRAW_BITS) - 1);
    low + (high - low) * picked as f32 / (1u64 << DRAW_BITS) as f32
}

/// The session's input delay in game seconds: its delay in steps times this step's game time (a test's own
/// when set) (C: scl_delay).
pub fn delay() -> f64 {
    let test = STATE.delay_test.get();
    if test >= 0.0 {
        return test;
    }
    let seconds = c_api::delay_steps() * c_api::step_dt();
    if seconds.is_finite() && seconds > 0.0 { seconds } else { 0.0 }
}

/// The power `t` seconds into a charge of `duration`: (t / duration) squared up to the duration, 1 for the
/// full `window` after it, then lost (0 and true) (C: scl_power_at).
pub fn power_at(t: f64, duration: f32, window: f64) -> (f32, bool) {
    if !(duration > 0.0) || !(t > 0.0) {
        return (0.0, false);
    }
    if t <= f64::from(duration) {
        let fraction = t as f32 / duration;
        return (fraction * fraction, false);
    }
    if t <= f64::from(duration) + window {
        return (1.0, false);
    }
    (0.0, true)
}

/// The drawn frame's game time: `now` (the step this frame's picture is of) plus the render's display offset
/// in steps (C: scl_display_now).
pub fn display_now(now: f64) -> f64 {
    let offset = match STATE.offset_test.get() {
        Some(_) => c_api::offset_test(),
        None => c_api::display_offset(),
    };
    now + (if offset.is_finite() { offset } else { 0.0 }) * c_api::step_dt()
}

/// X4's charge start global (the canonical player's) at the image or a test's region.
pub fn start_global() -> Address {
    image::address_in(c_api::base(), player::global::LRS_CHARGE_START.rva)
}

/// X4's charge duration global.
pub fn duration_global() -> Address {
    image::address_in(c_api::base(), player::global::LRS_CHARGE_DURATION.rva)
}
