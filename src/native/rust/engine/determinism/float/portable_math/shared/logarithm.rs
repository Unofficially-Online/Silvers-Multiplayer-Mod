//! Logarithm kernels, retaining both the near-one paths and the split table centers.
// Copyright (c) 2018, Arm Limited.
// SPDX-License-Identifier: MIT
// Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
// Permission to use, copy, modify, and distribute this
// software is freely granted, provided that this notice
// is preserved.
use super::tables::{LB, LN, LOG, LOG_NEAR, LOG2, LOG2_NEAR};
use super::{clear_low, invalid, power_of_two};

/// High part of log(2) used by the natural log and power tables.
pub(super) const LN2_HI: f64 = 0.6931471805598903;
/// Low part of log(2).
pub(super) const LN2_LO: f64 = 5.497923018708371e-14;
/// Upper part of 1/log(2).
const INV_HI: f64 = 1.4426950407214463;
/// Lower part of 1/log(2).
const INV_LO: f64 = 1.6751713164886512e-10;

/// Separate the exponent and the table interval, normalizing positive subnormals first.
fn reduce(x: f64, bits: u32) -> Result<(usize, f64, f64), f64> {
    let mut ix = x.to_bits();
    let high = (ix >> 48) as u32;
    if !(0x10..0x7ff0).contains(&high) {
        if ix << 1 == 0 {
            return Err(core::hint::black_box(-1.0) / 0.0);
        }
        if x == f64::INFINITY {
            return Err(x);
        }
        if high & 0x8000 != 0 || high & 0x7ff0 == 0x7ff0 {
            return Err(invalid(x));
        }
        ix = (x * power_of_two(52)).to_bits().wrapping_sub(52 << 52);
    }
    let tmp = ix.wrapping_sub(0x3fe6_0000_0000_0000);
    let index = (tmp >> (52 - bits)) & ((1 << bits) - 1);
    let k = (tmp as i64 >> 52) as f64;
    let z = f64::from_bits(ix.wrapping_sub(tmp & (0xfff << 52)));
    Ok((index as usize, k, z))
}

/// Natural logarithm, with a compensated quadratic term around one.
pub(super) fn log(x: f64) -> f64 {
    if ((1.0_f64 - 0.0625).to_bits()..(1.0_f64 + 0.064697265625).to_bits()).contains(&x.to_bits()) {
        if x == 1.0 {
            return 0.0;
        }
        let b = LOG_NEAR;
        let r = x - 1.0;
        let r2 = r * r;
        let r3 = r * r2;
        let y = r3
            * (b[1]
                + r * b[2]
                + r2 * b[3]
                + r3 * (b[4] + r * b[5] + r2 * b[6] + r3 * (b[7] + r * b[8] + r2 * b[9] + r3 * b[10])));
        let w = r * power_of_two(27);
        let rhi = r + w - w;
        let rlo = r - rhi;
        let w = rhi * rhi * b[0];
        let hi = r + w;
        let mut lo = r - hi + w;
        lo += b[0] * rlo * (rhi + r);
        return y + lo + hi;
    }
    let (index, k, z) = match reduce(x, 7) {
        Ok(parts) => parts,
        Err(value) => return value,
    };
    let (inv, logc, chi, clo) = LN[index];
    let r = (z - chi - clo) * inv;
    let w = k * LN2_HI + logc;
    let hi = w + r;
    let lo = w - hi + r + k * LN2_LO;
    let r2 = r * r;
    let a = LOG;
    lo + r2 * a[0] + r * r2 * (a[1] + r * a[2] + r2 * (a[3] + r * a[4])) + hi
}

/// Multiply a reduced argument by both parts of the base-two scale.
fn scale(r: f64) -> (f64, f64) {
    let hi = clear_low(r);
    let lo = r - hi;
    (hi * INV_HI, lo * INV_HI + r * INV_LO)
}

/// Binary logarithm.
pub(super) fn log2(x: f64) -> f64 {
    if ((1.0_f64 - 0.04239702224731445).to_bits()..(1.0_f64 + 0.044274330139160156).to_bits())
        .contains(&x.to_bits())
    {
        if x == 1.0 {
            return 0.0;
        }
        let b = LOG2_NEAR;
        let r = x - 1.0;
        let (hi, mut lo) = scale(r);
        let r2 = r * r;
        let r4 = r2 * r2;
        let p = r2 * (b[0] + r * b[1]);
        let y = hi + p;
        lo += hi - y + p;
        lo +=
            r4 * (b[2] + r * b[3] + r2 * (b[4] + r * b[5]) + r4 * (b[6] + r * b[7] + r2 * (b[8] + r * b[9])));
        return y + lo;
    }
    let (index, k, z) = match reduce(x, 6) {
        Ok(parts) => parts,
        Err(value) => return value,
    };
    let (inv, logc, chi, clo) = LB[index];
    let r = (z - chi - clo) * inv;
    let (t1, t2) = scale(r);
    let t3 = k + logc;
    let hi = t3 + t1;
    let lo = t3 - hi + t1 + t2;
    let r2 = r * r;
    let r4 = r2 * r2;
    let a = LOG2;
    let p = a[0] + r * a[1] + r2 * (a[2] + r * a[3]) + r4 * (a[4] + r * a[5]);
    lo + r2 * p + hi
}

/// Decimal logarithm, using the original split log(2) and reciprocal of ln(10).
pub(super) fn log10(mut x: f64) -> f64 {
    let mut high = (x.to_bits() >> 32) as u32;
    let mut k = 0;
    if high < 0x0010_0000 || high >> 31 != 0 {
        if x.to_bits() << 1 == 0 {
            return -1.0 / (x * x);
        }
        if high >> 31 != 0 {
            return (x - x) / 0.0;
        }
        k -= 54;
        x *= power_of_two(54);
        high = (x.to_bits() >> 32) as u32;
    } else if high >= 0x7ff0_0000 {
        return x;
    } else if x == 1.0 {
        return 0.0;
    }
    high += 0x3ff0_0000 - 0x3fe6_a09e;
    k += (high >> 20) as i32 - 1023;
    high = (high & 0x000f_ffff) + 0x3fe6_a09e;
    let f = f64::from_bits((u64::from(high) << 32) | (x.to_bits() & 0xffff_ffff)) - 1.0;
    let half = 0.5 * f * f;
    let s = f / (2.0 + f);
    let r = remainder(s);
    let hi = clear_low(f - half);
    let lo = f - hi - half + s * (half + r);
    let value = hi * 4.34294481878168880939e-01;
    let exponent = f64::from(k);
    let y = exponent * 3.01029995663611771306e-01;
    let mut residual = exponent * 3.69423907715893078616e-13
        + (lo + hi) * 2.50829467116452752298e-11
        + lo * 4.34294481878168880939e-01;
    let sum = y + value;
    residual += (y - sum) + value;
    residual + sum
}

/// Shared odd logarithm series for log10 and log1p.
pub(super) fn remainder(s: f64) -> f64 {
    let z = s * s;
    let w = z * z;
    let t1 = w * (3.999999999940941908e-01 + w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01));
    let t2 = z
        * (6.666666666666735130e-01
            + w * (2.857142874366239149e-01 + w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)));
    t2 + t1
}
