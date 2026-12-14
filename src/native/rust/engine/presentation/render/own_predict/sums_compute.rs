//! The turning channels of a later step, exactly, while only the mouse steers (for own_solver's path): X4 adds the
//! mouse steering, the keys and the stick and cuts the sum at 1, so with the same keys and stick a channel changes
//! as the mouse does. u keeps the model's answer when a turning key or the stick changed, and for yaw and roll
//! while the ship is rolled.
use core::ffi::{c_int, c_uint};

use x4::math;

use super::c_api;
use super::channels_find;
use super::slot::Held;
use super::types::{CHANNELS, KEYED, KEYED_CHANNELS, KEYS, RANGES, ROLLED, STATES, SUM_OUT, SUM_SAME};

/// `x` cut to [-1, 1] (C's opred_unit; NaN stays NaN).
fn unit(x: f64) -> f64 {
    x.clamp(-1.0, 1.0)
}

/// The keyed channels' bit: 1 the turning channels, 2 strafing.
fn bit_of(c: usize) -> c_int {
    if c < 3 { 1 } else { 2 }
}

/// The channels' sums of `held` (C's opred_sum): the mouse's share, the stick's (ranges 1 2 3) and the keys', cut
/// at 1.
fn sum(held: &Held) -> [f64; KEYED] {
    let mut sum = [0.0; KEYED];
    for (c, value) in sum.iter_mut().enumerate() {
        *value = if c < 3 { f64::from(held.cursor[c]) + f64::from(held.range[c]) } else { 0.0 };
    }
    for key in &KEYS {
        let at = channels_find::index(c_api::replay_states(), u32::from(key.id));
        if at >= 0 && held.state[at as usize] != 0 {
            for (value, share) in sum.iter_mut().zip(key.share) {
                *value += f64::from(share);
            }
        }
    }
    for value in &mut sum {
        *value = unit(*value);
    }
    sum
}

/// Which channel groups are their sums at this step (C's opred_sums): bit 0 the turning channels, bit 1
/// strafing; `differs` remembers the groups found otherwise while the stick or a key is out.
pub fn sums(now: &Held, u_now: &[f64; CHANNELS], differs: &mut c_uint) -> c_int {
    let sum = sum(now);
    let mut same: c_int = 3;
    let mut out: c_int = 0;
    for c in 0..KEYED {
        let bit = bit_of(c);
        let off = math::fabs(u_now[KEYED_CHANNELS[c]] - sum[c]);
        if off.is_nan() || off >= SUM_SAME {
            same &= !bit;
        }
        let mouse = if c < 3 { f64::from(now.cursor[c]) } else { 0.0 };
        if math::fabs(sum[c] - mouse) > SUM_OUT {
            out |= bit;
        }
    }
    *differs = (*differs & !(out as c_uint)) | ((out & !same) as c_uint);
    same & !(*differs as c_int)
}

/// Whether X4's input state `id` is a turning or strafing key (C's id ranges 2..9, 0x12, 0x13, 0x70..0x77: the
/// ids of the key table).
fn is_key(id: u16) -> bool {
    KEYS.iter().any(|key| key.id == id)
}

/// The channels of a later step held as `then` (C's opred_mouse): the exact groups are their sums; else, with the
/// same keys and stick as `now`, the turning channels follow the mouse (yaw and roll only while not rolled).
pub fn mouse(now: &Held, u_now: &[f64; CHANNELS], then: &Held, exact: c_int, u: &mut [f64; CHANNELS]) {
    let sum = sum(then);
    for c in 0..KEYED {
        if exact & bit_of(c) != 0 {
            // The channels are the sums at this step (sums): so they will be.
            u[KEYED_CHANNELS[c]] = sum[c];
        }
    }
    if exact & 1 != 0 {
        return;
    }
    let states = c_api::replay_states();
    for i in 0..STATES {
        if is_key(states[i]) && now.state[i] != then.state[i] {
            return;
        }
    }
    let ranges = c_api::replay_ranges();
    for i in 0..RANGES {
        if (1..=3).contains(&ranges[i]) && now.range[i] != then.range[i] {
            return;
        }
    }
    let rolled = math::fabs(u_now[2]) > ROLLED || math::fabs(f64::from(then.cursor[2])) > ROLLED;
    for i in 0..3 {
        if i == 1 || !rolled {
            u[i] = unit(f64::from(then.cursor[i]) + u_now[i] - unit(f64::from(now.cursor[i])));
        }
    }
}
