//! Remainder, Euclidean norm and cube root from pm_misc.h.
// Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
// Permission to use, copy, modify, and distribute this
// software is freely granted, provided that this notice
// is preserved.
use super::{power_of_two, sqrt, top};

/// Extract the leading bit and adjusted exponent, including a subnormal significand.
fn normalize(x: f64) -> (u64, i32) {
    let bits = x.to_bits();
    let exponent = top(x);
    if exponent != 0 {
        return ((bits & ((1 << 52) - 1)) | (1 << 52), exponent);
    }
    let shift = (bits << 12).leading_zeros() as i32;
    (bits << (shift + 1), -shift)
}

/// Reduce magnitudes by binary long division, then put the dividend sign back.
pub(super) fn fmod(x: f64, y: f64) -> f64 {
    if y.to_bits() << 1 == 0 || y.is_nan() || top(x) == 0x7ff {
        return (x * y) / (x * y);
    }
    if x.to_bits() << 1 <= y.to_bits() << 1 {
        return if x.to_bits() << 1 == y.to_bits() << 1 { 0.0 * x } else { x };
    }
    let (mut value, mut ex) = normalize(x);
    let (base, ey) = normalize(y);
    loop {
        if value >= base {
            value -= base;
            if value == 0 {
                return 0.0 * x;
            }
        }
        if ex == ey {
            break;
        }
        value <<= 1;
        ex -= 1;
    }
    while value >> 52 == 0 {
        value <<= 1;
        ex -= 1;
    }
    if ex > 0 {
        value -= 1 << 52;
        value |= (ex as u64) << 52;
    } else {
        value >>= 1 - ex;
    }
    f64::from_bits(value | (x.to_bits() & (1 << 63)))
}

/// Recover the low part of a square using the split product.
fn square(x: f64) -> (f64, f64) {
    let split = x * (power_of_two(27) + 1.0);
    let high = x - split + split;
    let low = x - high;
    let value = x * x;
    (value, high * high - value + 2.0 * high * low + low * low)
}

/// Scale large or small operands together before adding the square residuals.
pub(super) fn hypot(a: f64, b: f64) -> f64 {
    let (mut x, mut y) = (a.abs(), b.abs());
    if x.to_bits() < y.to_bits() {
        core::mem::swap(&mut x, &mut y);
    }
    let (ex, ey) = (top(x), top(y));
    if ey == 0x7ff {
        return y;
    }
    if ex == 0x7ff || y.to_bits() == 0 {
        return x;
    }
    if ex - ey > 64 {
        return x + y;
    }
    let mut z = 1.0;
    if ex > 1023 + 510 {
        z = power_of_two(700);
        x *= power_of_two(-700);
        y *= power_of_two(-700);
    } else if ey < 1023 - 450 {
        z = power_of_two(-700);
        x *= power_of_two(700);
        y *= power_of_two(700);
    }
    let (hx, lx) = square(x);
    let (hy, ly) = square(y);
    z * sqrt(ly + lx + hy + hx)
}

/// Refine the high-word approximation, round the intermediate and apply the last correction.
pub(super) fn cbrt(x: f64) -> f64 {
    let mut high = x.abs().to_bits() >> 32;
    if high >= 0x7ff0_0000 {
        return x + x;
    }
    if high < 0x0010_0000 {
        high = (x * power_of_two(54)).abs().to_bits() >> 32;
        if high == 0 {
            return x;
        }
        high = high / 3 + 696219795;
    } else {
        high = high / 3 + 715094163;
    }
    let mut t = f64::from_bits((x.to_bits() & (1 << 63)) | (high << 32));
    let r = (t * t) * (t / x);
    t *= (1.87595182427177009643 + r * (-1.88497979543377169875 + r * 1.621429720105354466140))
        + ((r * r) * r) * (-0.758397934778766047437 + r * 0.145996192886612446982);
    t = f64::from_bits((t.to_bits() + 0x8000_0000) & 0xffff_ffff_c000_0000);
    let s = t * t;
    let r = x / s;
    let w = t + t;
    let r = (r - t) / (w + r);
    t + t * r
}
