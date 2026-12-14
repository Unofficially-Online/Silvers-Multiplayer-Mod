//! Power uses a wider logarithm residual and a signed exponential.
// Copyright (c) 2018, Arm Limited.
// SPDX-License-Identifier: MIT
use super::exponential::{extreme, power};
use super::logarithm::{LN2_HI, LN2_LO};
use super::tables::{POWER, POWER_LOG};
use super::{clear_low, invalid, power_of_two, top};

/// High and low parts of the logarithm of a normalized positive input.
fn logarithm(ix: u64) -> (f64, f64) {
    let tmp = ix.wrapping_sub(0x3fe6_9555_0000_0000);
    let i = (tmp >> 45) as usize & 127;
    let k = (tmp as i64 >> 52) as f64;
    let bits = ix.wrapping_sub(tmp & (0xfff << 52));
    let z = f64::from_bits(bits);
    let (inv, logc, tail) = POWER_LOG[i];
    let zhi = clear_low(f64::from_bits(bits + (1 << 31)));
    let zlo = z - zhi;
    let rhi = zhi * inv - 1.0;
    let rlo = zlo * inv;
    let r = rhi + rlo;
    let t1 = k * LN2_HI + logc;
    let t2 = t1 + r;
    let lo1 = k * LN2_LO + tail;
    let lo2 = t1 - t2 + r;
    let a = POWER;
    let ar = a[0] * r;
    let ar2 = r * ar;
    let ar3 = r * ar2;
    let arhi = a[0] * rhi;
    let arhi2 = rhi * arhi;
    let hi = t2 + arhi2;
    let lo3 = rlo * (ar + arhi);
    let lo4 = t2 - hi + arhi2;
    let p = ar3 * (a[1] + r * a[2] + ar2 * (a[3] + r * a[4] + ar2 * (a[5] + r * a[6])));
    let lo = lo1 + lo2 + lo3 + lo4 + p;
    let result = hi + lo;
    (result, hi - result + lo)
}

/// Return the parity of an integral exponent and None for a fraction.
fn odd(y: f64) -> Option<bool> {
    let exponent = top(y);
    if exponent < 1023 {
        return None;
    }
    if exponent > 1075 {
        return Some(false);
    }
    let unit = 1_u64 << (1075 - exponent);
    (y.to_bits() & (unit - 1) == 0).then_some(y.to_bits() & unit != 0)
}

/// Split the significand at bit 27 for the uncompounded product.
fn split(x: f64) -> f64 {
    f64::from_bits(x.to_bits() & (u64::MAX << 27))
}

/// General power after the three folded exponents have been handled at caller precision.
pub(super) fn pow(x: f64, y: f64) -> f64 {
    let mut ix = x.to_bits();
    let mut negative = false;
    let unusual_y = !(0x3be..0x43e).contains(&top(y));
    if !(1..0x7ff).contains(&(ix >> 52)) || unusual_y {
        if y == 0.0 || !y.is_finite() {
            if y == 0.0 || x == 1.0 {
                return 1.0;
            }
            if x.is_nan() || y.is_nan() {
                return x + y;
            }
            if x.abs() == 1.0 {
                return 1.0;
            }
            if (x.abs() < 1.0) == y.is_sign_positive() {
                return 0.0;
            }
            return y * y;
        }
        if x == 0.0 || !x.is_finite() {
            let mut square = x * x;
            if x.is_sign_negative() && odd(y) == Some(true) {
                square = -square;
            }
            return if y.is_sign_negative() { core::hint::black_box(1.0 / square) } else { square };
        }
        if x.is_sign_negative() {
            let Some(is_odd) = odd(y) else {
                return invalid(x);
            };
            negative = is_odd;
            ix = x.abs().to_bits();
        }
        if unusual_y {
            if ix == 1.0_f64.to_bits() {
                return 1.0;
            }
            if top(y) < 0x3be {
                return if ix > 1.0_f64.to_bits() { 1.0 + y } else { 1.0 - y };
            }
            return extreme((ix > 1.0_f64.to_bits()) == y.is_sign_positive(), false);
        }
        if top(x) == 0 {
            ix = (x * power_of_two(52)).abs().to_bits().wrapping_sub(52 << 52);
        }
    }
    let (hi, lo) = logarithm(ix);
    let yhi = split(y);
    let ylo = y - yhi;
    let lhi = split(hi);
    let llo = hi - lhi + lo;
    power(yhi * lhi, ylo * lhi + y * llo, negative)
}
