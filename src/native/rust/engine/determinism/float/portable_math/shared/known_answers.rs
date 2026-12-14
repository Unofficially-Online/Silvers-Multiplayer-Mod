//! The version-one known-answer sweep in the order consumed by x4pm_kat.
use super::portable_math::*;
use super::{BASIS, hash_bytes};

/// Fixed input bit patterns, including a signaling NaN.
const EDGES: [u64; 24] = [
    0x0000000000000000,
    0x8000000000000000,
    0x0000000000000001,
    0x000fffffffffffff,
    0x0010000000000000,
    0x3ff0000000000000,
    0xbff0000000000000,
    0x4000000000000000,
    0x3fe0000000000000,
    0x3ff921fb54442d18,
    0x400921fb54442d18,
    0x4012d97c7f3321d2,
    0x7fefffffffffffff,
    0x7ff0000000000000,
    0xfff0000000000000,
    0x7ff8000000000000,
    0x7ff4000000000001,
    0x7e37e43c8800759c,
    0x4086232bdd7abcd2,
    0xc0874910d52d3051,
    0x3e45798ee2308c3a,
    0x41d0000000000000,
    0x4330000000000001,
    0xc330000000000000,
];

/// Mix every binary64 result, including both outputs of the paired entry.
fn wide(mut hash: u64, x: f64, y: f64) -> u64 {
    for f in
        [sin, cos, tan, asin, acos, atan, exp, exp2, expm1, log, log2, log10, log1p, cbrt, sinh, cosh, tanh]
    {
        hash = hash_bytes(hash, &f(x).to_le_bytes());
    }
    for f in [atan2, pow, fmod, hypot] {
        hash = hash_bytes(hash, &f(x, y).to_le_bytes());
    }
    let (mut s, mut c) = (0.0, 0.0);
    sincos(x, &mut s, &mut c);
    hash = hash_bytes(hash, &s.to_le_bytes());
    hash_bytes(hash, &c.to_le_bytes())
}

/// Mix the matching binary32 results four bytes at a time.
fn narrow(mut hash: u64, x: f32, y: f32) -> u64 {
    for f in [
        sinf, cosf, tanf, asinf, acosf, atanf, expf, exp2f, expm1f, logf, log2f, log10f, log1pf, cbrtf,
        sinhf, coshf, tanhf,
    ] {
        hash = hash_bytes(hash, &f(x).to_le_bytes());
    }
    for f in [atan2f, powf, fmodf, hypotf] {
        hash = hash_bytes(hash, &f(x, y).to_le_bytes());
    }
    let (mut s, mut c) = (0.0, 0.0);
    sincosf(x, &mut s, &mut c);
    hash = hash_bytes(hash, &s.to_le_bytes());
    hash_bytes(hash, &c.to_le_bytes())
}

/// Draw one SplitMix64 word and optionally move its magnitude into the middle interval.
fn draw(state: &mut u64, moderate: bool) -> u64 {
    *state = state.wrapping_add(0x9e3779b97f4a7c15);
    let mut value = *state;
    value = (value ^ (value >> 30)).wrapping_mul(0xbf58476d1ce4e5b9);
    value = (value ^ (value >> 27)).wrapping_mul(0x94d049bb133111eb);
    value ^= value >> 31;
    if moderate {
        let exponent = 1013 + (value >> 52 & 15) + (value >> 56 & 3);
        value = (value & 0x800fffffffffffff) | (exponent << 52);
    }
    value
}

/// Combine fixed pairs and the pseudo-random sequence into the installation check.
pub(super) fn digest() -> u64 {
    let mut hash = BASIS;
    for a in EDGES {
        for &b in EDGES.iter().step_by(5) {
            let (x, y) = (f64::from_bits(a), f64::from_bits(b));
            hash = wide(hash, x, y);
            hash = narrow(hash, x as f32, y as f32);
        }
    }
    let mut state = 0x58344d504b415431;
    for i in 0..2048 {
        let a = draw(&mut state, i & 1 != 0);
        let b = draw(&mut state, i & 1 != 0);
        hash = wide(hash, f64::from_bits(a), f64::from_bits(b));
        hash = narrow(hash, f32::from_bits((a >> 32) as u32), f32::from_bits(b as u32));
    }
    hash
}
