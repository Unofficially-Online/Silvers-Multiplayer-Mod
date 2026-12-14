//! Reduce finite arguments to a quadrant and a split remainder as in pm_kernels.h.
// Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
// Permission to use, copy, modify, and distribute this
// software is freely granted, provided that this notice
// is preserved.
use super::{power_of_two, top};
use x4::float::{floor, to_i32_c};

/// First 33 bits of pi/2.
const HEAD: f64 = 1.57079632673412561417e+00;
/// Residual after the first subtraction.
const TAIL: f64 = 6.07710050650619224932e-11;
/// Width of each chunk of the base-2^24 product.
const RADIX: f64 = 16777216.0;
/// Number of extra terms for the library's two-component result (precision 1).
const EXTRA: usize = 4;

/// Subtract one of the first four multiples directly unless the high bits nearly cancel.
pub(super) fn reduce(x: f64) -> (i32, f64, f64) {
    let high = x.abs().to_bits() >> 32;
    let multiple = if high <= 0x400f_6a7a {
        if high & 0xfffff == 0x921fb {
            return medium(x);
        }
        if high <= 0x4002_d97c { 1 } else { 2 }
    } else if high <= 0x401c_463b {
        if high == 0x4012_d97c || high == 0x4019_21fb {
            return medium(x);
        }
        if high <= 0x4015_fdbc { 3 } else { 4 }
    } else if high < 0x4139_21fb {
        return medium(x);
    } else {
        return large(x);
    };
    let (head, tail) = (f64::from(multiple) * HEAD, f64::from(multiple) * TAIL);
    if x.is_sign_negative() {
        let z = x + head;
        let hi = z + tail;
        (-multiple, hi, (z - hi) + tail)
    } else {
        let z = x - head;
        let hi = z - tail;
        (multiple, hi, (z - hi) - tail)
    }
}

/// Add one or two correction terms if the subtraction lost too many bits.
fn medium(x: f64) -> (i32, f64, f64) {
    let shift = 1.5 * power_of_two(52);
    let mut count = x * 6.36619772367581382433e-01 + shift - shift;
    let mut n = to_i32_c(count);
    let mut r = x - count * HEAD;
    let mut w = count * TAIL;
    if r - w < -core::f64::consts::FRAC_PI_4 {
        n -= 1;
        count -= 1.0;
        r = x - count * HEAD;
        w = count * TAIL;
    } else if r - w > core::f64::consts::FRAC_PI_4 {
        n += 1;
        count += 1.0;
        r = x - count * HEAD;
        w = count * TAIL;
    }
    let mut hi = r - w;
    for (lost, head, tail) in [
        (16, 6.07710050630396597660e-11, 2.02226624879595063154e-21),
        (49, 2.02226624871116645580e-21, 8.47842766036889956997e-32),
    ] {
        if top(x) - top(hi) <= lost {
            break;
        }
        let saved = r;
        w = count * head;
        r = saved - w;
        w = count * tail - ((saved - r) - w);
        hi = r - w;
    }
    (n, hi, (r - hi) - w)
}

/// One convolution term of the significant 24-bit digits and the selected portion of 2/pi.
fn product(digits: &[f64], offset: usize) -> f64 {
    let mut total = 0.0;
    for (i, &digit) in digits.iter().enumerate() {
        let factor = if i > offset { 0.0 } else { f64::from(INVERSE[offset - i]) };
        total += digit * factor;
    }
    total
}

/// Extract the low quadrant bits and complement the fractional digits when rounding up.
fn distill(q: &[f64], words: &mut [i32], exponent: i32) -> (i32, bool, f64) {
    let mut z = q[words.len()];
    for (word, &term) in words.iter_mut().zip(q.iter().rev().skip(1)) {
        let carry = f64::from(to_i32_c(power_of_two(-24) * z));
        *word = to_i32_c(z - RADIX * carry);
        z = term + carry;
    }
    z *= power_of_two(exponent);
    z -= 8.0 * floor(z * 0.125);
    let mut n = to_i32_c(z);
    z -= f64::from(n);
    let last = words.len() - 1;
    let round = if exponent > 0 {
        let integer = words[last] >> (24 - exponent);
        n += integer;
        words[last] -= integer << (24 - exponent);
        words[last] >> (23 - exponent)
    } else if exponent == 0 {
        words[last] >> 23
    } else if z >= 0.5 {
        2
    } else {
        0
    };
    if round > 0 {
        n += 1;
        let mut carry = false;
        for word in &mut *words {
            if carry {
                *word = 0xffffff - *word;
            } else if *word != 0 {
                carry = true;
                *word = 0x1000000 - *word;
            }
        }
        if exponent == 1 {
            words[last] &= 0x7fffff;
        }
        if exponent == 2 {
            words[last] &= 0x3fffff;
        }
        if round == 2 {
            z = 1.0 - z;
            if carry {
                z -= 1.0 * power_of_two(exponent);
            }
        }
    }
    (n & 7, round != 0, z)
}

/// Multiply the fractional product back by pi/2 and recover its rounding residual.
fn compress(words: &[i32], exponent: i32) -> (f64, f64) {
    let mut q = [0.0; 20];
    let mut partial = [0.0; 20];
    let mut weight = 1.0 * power_of_two(exponent);
    let last = words.len() - 1;
    for i in (0..=last).rev() {
        q[i] = weight * f64::from(words[i]);
        weight *= power_of_two(-24);
    }
    for i in (0..=last).rev() {
        let mut term = 0.0;
        for k in 0..=EXTRA.min(last - i) {
            term += HALF_PI[k] * q[i + k];
        }
        partial[last - i] = term;
    }
    let mut hi = 0.0;
    for &term in partial[..=last].iter().rev() {
        hi += term;
    }
    let mut lo = partial[0] - hi;
    for &term in &partial[1..=last] {
        lo += term;
    }
    (hi, lo)
}

/// Payne-Hanek reduction for large finite numbers, extending the convolution on exact cancellation.
fn large(x: f64) -> (i32, f64, f64) {
    let mut digits = [0.0; 3];
    let mut z = f64::from_bits((x.to_bits() & ((1 << 52) - 1)) | (1046 << 52));
    for digit in &mut digits[..2] {
        *digit = f64::from(to_i32_c(z));
        z = (z - *digit) * RADIX;
    }
    digits[2] = z;
    let len = if z != 0.0 {
        3
    } else if digits[1] != 0.0 {
        2
    } else {
        1
    };
    let initial = top(x) - 1046;
    let start = ((initial - 3) / 24).max(0) as usize;
    let mut exponent = initial - 24 * (start as i32 + 1);
    let mut q = [0.0; 20];
    let mut words = [0; 20];
    let mut last = EXTRA;
    let mut next = 0;
    let (n, rounded, mut z) = loop {
        for (i, term) in q.iter_mut().enumerate().take(last + 1).skip(next) {
            *term = product(&digits[..len], start + i);
        }
        let parts = distill(&q[..=last], &mut words[..last], exponent);
        if parts.2 != 0.0 || words[EXTRA..last].iter().any(|&v| v != 0) {
            break parts;
        }
        let extra = words[..EXTRA].iter().rev().take_while(|&&v| v == 0).count() + 1;
        next = last + 1;
        last += extra;
    };
    if z == 0.0 {
        loop {
            last -= 1;
            exponent -= 24;
            if words[last] != 0 {
                break;
            }
        }
    } else {
        z *= power_of_two(-exponent);
        if z >= RADIX {
            let carry = f64::from(to_i32_c(power_of_two(-24) * z));
            words[last] = to_i32_c(z - RADIX * carry);
            last += 1;
            exponent += 24;
            words[last] = to_i32_c(carry);
        } else {
            words[last] = to_i32_c(z);
        }
    }
    let (hi, lo) = compress(&words[..=last], exponent);
    let (hi, lo) = if rounded { (-hi, -lo) } else { (hi, lo) };
    if x.is_sign_negative() { (-n, -hi, -lo) } else { (n, hi, lo) }
}

/// Base-2^24 digits of 2/pi.
const INVERSE: [i32; 66] = [
    0xA2F983, 0x6E4E44, 0x1529FC, 0x2757D1, 0xF534DD, 0xC0DB62, 0x95993C, 0x439041, 0xFE5163, 0xABDEBB,
    0xC561B7, 0x246E3A, 0x424DD2, 0xE00649, 0x2EEA09, 0xD1921C, 0xFE1DEB, 0x1CB129, 0xA73EE8, 0x8235F5,
    0x2EBB44, 0x84E99C, 0x7026B4, 0x5F7E41, 0x3991D6, 0x398353, 0x39F49C, 0x845F8B, 0xBDF928, 0x3B1FF8,
    0x97FFDE, 0x05980F, 0xEF2F11, 0x8B5A0A, 0x6D1F6D, 0x367ECF, 0x27CB09, 0xB74F46, 0x3F669E, 0x5FEA2D,
    0x7527BA, 0xC7EBE5, 0xF17B3D, 0x0739F7, 0x8A5292, 0xEA6BFB, 0x5FB11F, 0x8D5D08, 0x560330, 0x46FC7B,
    0x6BABF0, 0xCFBC20, 0x9AF436, 0x1DA9E3, 0x91615E, 0xE61B08, 0x659985, 0x5F14A0, 0x68408D, 0xFFD880,
    0x4D7327, 0x310606, 0x1556CA, 0x73A8C9, 0x60E27B, 0xC08C6B,
];

/// Leading chunks of pi/2 for the two-word remainder.
const HALF_PI: [f64; 5] = [
    1.57079625129699707031e+00,
    7.54978941586159635335e-08,
    5.39030252995776476554e-15,
    3.28200341580791294123e-22,
    1.27065575308067607349e-29,
];
