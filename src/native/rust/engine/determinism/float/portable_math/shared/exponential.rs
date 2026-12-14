//! Shared 128-way reduction for exp, exp2 and pow, with split scaling at the range limits.
// Copyright (c) 2018, Arm Limited.
// SPDX-License-Identifier: MIT
use super::tables::{EXP, EXP2, SCALE};
use super::{power_of_two, top};
use core::hint::black_box;

/// Overflow or underflow with the sign and exception-producing multiply of pm_math_xflow.
pub(super) fn extreme(overflow: bool, negative: bool) -> f64 {
    let y = power_of_two(if overflow { 769 } else { -767 });
    black_box(if negative { -y } else { y }) * y
}

/// Handle the extra exponent bit and round just once on the way into the subnormal range.
fn scaled_tail(bits: u64, tmp: f64, k: u64, binary: bool, signed: bool) -> f64 {
    if k & 0x8000_0000 == 0 {
        let shift = if binary { 1 } else { 1009 };
        let scale = f64::from_bits(bits.wrapping_sub((shift as u64) << 52));
        return power_of_two(shift) * (scale + scale * tmp);
    }
    let bits = bits.wrapping_add(1022_u64 << 52);
    let scale = f64::from_bits(bits);
    let mut y = scale + scale * tmp;
    if (if signed { y.abs() } else { y }) < 1.0 {
        let one = if signed && y < 0.0 { -1.0 } else { 1.0 };
        let correction = scale - y + scale * tmp;
        let hi = one + y;
        let lo = one - hi + y + correction;
        y = (hi + lo) - one;
        if y == 0.0 {
            y = if signed { f64::from_bits(bits & (1 << 63)) } else { 0.0 };
        }
        black_box(black_box(f64::MIN_POSITIVE) * f64::MIN_POSITIVE);
    }
    f64::MIN_POSITIVE * y
}

/// Distinguish the two exponential functions from power's compensated, signed result.
#[derive(Clone, Copy)]
enum Reduction {
    /// Base e, no low part.
    Natural,
    /// Base two with a distinct rounding shift.
    Binary,
    /// Base e with a low part and a sign for an odd integral exponent.
    Power {
        /// Residual from the logarithm product.
        tail: f64,
        /// Negate the final scale.
        negative: bool,
    },
}

/// Reduce to one interval, evaluate in C order and apply the encoded scale.
fn evaluate(x: f64, mode: Reduction) -> f64 {
    let negative = matches!(mode, Reduction::Power { negative: true, .. });
    let binary = matches!(mode, Reduction::Binary);
    let signed = matches!(mode, Reduction::Power { .. });
    let exponent = top(x);
    if exponent < 1023 - 54 {
        let y = 1.0 + x;
        return if negative { -y } else { y };
    }
    if exponent >= 1023 + 10 {
        if !signed {
            if x == f64::NEG_INFINITY {
                return 0.0;
            }
            if exponent == 0x7ff {
                return 1.0 + x;
            }
        }
        if !binary || x.is_sign_positive() || x <= -1075.0 {
            return extreme(x.is_sign_positive(), negative);
        }
    }
    let shift = if binary { power_of_two(52) * 1.5 / 128.0 } else { power_of_two(52) * 1.5 };
    let z = if binary { x } else { (1.4426950408889634 * 128.0) * x };
    let rounded = z + shift;
    let k = rounded.to_bits();
    let kd = rounded - shift;
    let mut r = if binary { x - kd } else { x + kd * -0.005415212348111709 + kd * -1.2864023111638346e-14 };
    if let Reduction::Power { tail, .. } = mode {
        r += tail;
    }
    let (tail, high) = SCALE[k as usize & 127];
    let bias = if negative { 0x800 << 7 } else { 0 };
    let bits = high.wrapping_add(k.wrapping_add(bias) << 45);
    let tail = f64::from_bits(tail);
    let r2 = r * r;
    let tmp = if binary {
        tail + r * EXP2[0] + r2 * (EXP2[1] + r * EXP2[2]) + r2 * r2 * (EXP2[3] + r * EXP2[4])
    } else {
        tail + r + r2 * (EXP[0] + r * EXP[1]) + r2 * r2 * (EXP[2] + r * EXP[3])
    };
    if (binary && x.abs() > 928.0) || (!binary && exponent >= 1023 + 9) {
        return scaled_tail(bits, tmp, k, binary, signed);
    }
    let scale = f64::from_bits(bits);
    scale + scale * tmp
}

/// Natural exponential.
pub(super) fn exp(x: f64) -> f64 {
    evaluate(x, Reduction::Natural)
}

/// Base-two exponential.
pub(super) fn exp2(x: f64) -> f64 {
    evaluate(x, Reduction::Binary)
}

/// Final exponential of the high and low product in pow.
pub(super) fn power(x: f64, tail: f64, negative: bool) -> f64 {
    evaluate(x, Reduction::Power { tail, negative })
}
