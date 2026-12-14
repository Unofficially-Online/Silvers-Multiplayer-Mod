//! Compensated expm1 and log1p and the hyperbolic functions from pm_misc.h.
// Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
// Permission to use, copy, modify, and distribute this
// software is freely granted, provided that this notice
// is preserved.
use super::{exponential::exp, power_of_two};
use core::hint::black_box;
use x4::float::to_i32_c;

/// High part of ln(2) for the expm1 and log1p reductions.
const HIGH: f64 = 6.93147180369123816490e-01;
/// Remaining low part of ln(2).
const LOW: f64 = 1.90821492927058770002e-10;

/// Reduce the argument and reconstruct exp(x) - 1 without cancellation at zero.
pub(super) fn expm1(mut x: f64) -> f64 {
    let high = x.abs().to_bits() >> 32;
    let negative = x.is_sign_negative();
    if high >= 0x4043_687a {
        if x.is_nan() {
            return x;
        }
        if negative {
            return -1.0;
        }
        if x > 7.09782712893383973096e+02 {
            return x * power_of_two(1023);
        }
    }
    let (mut k, mut correction) = (0, 0.0);
    if high > 0x3fd6_2e42 {
        let (hi, lo) = if high < 0x3ff0_a2b2 {
            if negative {
                k = -1;
                (x + HIGH, -LOW)
            } else {
                k = 1;
                (x - HIGH, LOW)
            }
        } else {
            k = to_i32_c(1.44269504088896338700 * x + if negative { -0.5 } else { 0.5 });
            let t = f64::from(k);
            (x - t * HIGH, t * LOW)
        };
        x = hi - lo;
        correction = (hi - x) - lo;
    } else if high < 0x3c90_0000 {
        if high < 0x0010_0000 {
            black_box(x as f32);
        }
        return x;
    }
    let half = 0.5 * x;
    let square = x * half;
    let r = 1.0
        + square
            * (-3.33333333333331316428e-02
                + square
                    * (1.58730158725481460165e-03
                        + square
                            * (-7.93650757867487942473e-05
                                + square
                                    * (4.00821782732936239552e-06
                                        + square * (-2.01099218183624371326e-07)))));
    let t = 3.0 - r * half;
    let mut e = square * ((r - t) / (6.0 - x * t));
    if k == 0 {
        return x - (x * e - square);
    }
    e = x * (e - correction) - correction;
    e -= square;
    match k {
        -1 => 0.5 * (x - e) - 0.5,
        1 if x < -0.25 => -2.0 * (e - (x + 0.5)),
        1 => 1.0 + 2.0 * (x - e),
        2..=19 => (x - e + (1.0 - power_of_two(-k))) * power_of_two(k),
        20..=56 => (x - (e + power_of_two(-k)) + 1.0) * power_of_two(k),
        _ => {
            let y = x - e + 1.0;
            let scaled = if k == 1024 { y * 2.0 * power_of_two(1023) } else { y * power_of_two(k) };
            scaled - 1.0
        }
    }
}

/// Recover the rounding error of 1 + x and scale into the log1p approximation interval.
fn reduce(x: f64) -> (f64, f64, f64) {
    let u = 1.0 + x;
    let high = (u.to_bits() >> 32) + (0x3ff0_0000 - 0x3fe6_a09e);
    let k = (high >> 20) as i32 - 1023;
    let c = if k < 54 {
        let error = if k >= 2 { 1.0 - (u - x) } else { x - (u - 1.0) };
        error / u
    } else {
        0.0
    };
    let high = (high & 0x000f_ffff) + 0x3fe6_a09e;
    let f = f64::from_bits((high << 32) | (u.to_bits() & 0xffff_ffff)) - 1.0;
    (f, c, f64::from(k))
}

/// Natural log of 1 + x with its separate small-input path.
pub(super) fn log1p(x: f64) -> f64 {
    let high = (x.to_bits() >> 32) as u32;
    let (f, c, k) = if high < 0x3fda_827a || high >> 31 != 0 {
        if high >= 0xbff0_0000 {
            if x == -1.0 {
                return x / 0.0;
            }
            return (x - x) / 0.0;
        }
        if high << 1 < 0x3ca0_0000 << 1 {
            if high & 0x7ff0_0000 == 0 {
                black_box(x as f32);
            }
            return x;
        }
        if high <= 0xbfd2_bec4 { (x, 0.0, 0.0) } else { reduce(x) }
    } else if high >= 0x7ff0_0000 {
        return x;
    } else {
        reduce(x)
    };
    let half = 0.5 * f * f;
    let s = f / (2.0 + f);
    s * (half + super::logarithm::remainder(s)) + (k * LOW + c) - half + f + k * HIGH
}

/// Half of an exponential near overflow, keeping the scale in two multiplications.
fn large(x: f64, sign: f64) -> f64 {
    let scale = power_of_two(1021);
    exp(x - 1416.0996898839683) * (sign * scale) * scale
}

/// Hyperbolic sine.
pub(super) fn sinh(x: f64) -> f64 {
    let h = if x.is_sign_negative() { -0.5 } else { 0.5 };
    let high = x.abs().to_bits() >> 32;
    if high >= 0x4086_2e42 {
        return large(x.abs(), 2.0 * h);
    }
    let t = expm1(x.abs());
    if high < 0x3ff0_0000 {
        if high < 0x3ff0_0000 - (26 << 20) {
            return x;
        }
        return h * (2.0 * t - t * t / (t + 1.0));
    }
    h * (t + t / (t + 1.0))
}

/// Hyperbolic cosine.
pub(super) fn cosh(x: f64) -> f64 {
    let x = x.abs();
    let high = x.to_bits() >> 32;
    if high < 0x3fe6_2e42 {
        if high < 0x3ff0_0000 - (26 << 20) {
            black_box(x + power_of_two(120));
            return 1.0;
        }
        let t = expm1(x);
        return 1.0 + t * t / (2.0 * (1.0 + t));
    }
    if high < 0x4086_2e42 {
        let t = exp(x);
        return 0.5 * (t + 1.0 / t);
    }
    large(x, 1.0)
}

/// Hyperbolic tangent, restoring the sign even for a zero result.
pub(super) fn tanh(input: f64) -> f64 {
    let x = input.abs();
    let high = x.to_bits() >> 32;
    let t = if high > 0x3fe1_93ea {
        if high > 0x4034_0000 {
            1.0 - 0.0 / x
        } else {
            let t = expm1(2.0 * x);
            1.0 - 2.0 / (t + 2.0)
        }
    } else if high > 0x3fd0_58ae {
        let t = expm1(2.0 * x);
        t / (t + 2.0)
    } else if high >= 0x0010_0000 {
        let t = expm1(-2.0 * x);
        -t / (t + 2.0)
    } else {
        black_box(x as f32);
        x
    };
    if input.is_sign_negative() { -t } else { t }
}
