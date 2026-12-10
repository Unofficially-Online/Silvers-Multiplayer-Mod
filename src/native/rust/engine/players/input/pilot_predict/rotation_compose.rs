//! Rotations (pose.h): products, the rotation vector and back, re-orthonormalising, the angle between two.
//! Row convention: a parent vector is the sum of the local components times the rows. Every sum in C's order.
use x4::math::{atan2, cos, sin, sqrt};

/// predict_dot3: a . b.
pub fn dot3(a: &[f64], b: &[f64]) -> f64 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}

/// predict_mul: a b.
pub fn mul(a: &[f64; 9], b: &[f64; 9]) -> [f64; 9] {
    let mut t = [0.0; 9];
    for i in 0..3 {
        for j in 0..3 {
            t[3 * i + j] = a[3 * i] * b[j] + a[3 * i + 1] * b[3 + j] + a[3 * i + 2] * b[6 + j];
        }
    }
    t
}

/// predict_mul_transposed: a b^T.
pub fn mul_transposed(a: &[f64; 9], b: &[f64; 9]) -> [f64; 9] {
    let mut t = [0.0; 9];
    for i in 0..3 {
        for j in 0..3 {
            t[3 * i + j] = dot3(&a[3 * i..], &b[3 * j..]);
        }
    }
    t
}

/// predict_log: the rotation vector of E (the rotation taking R0 to R1 = E R0, in R0's local frame).
pub fn log(e: &[f64; 9]) -> [f64; 3] {
    let s = [(e[5] - e[7]) * 0.5, (e[6] - e[2]) * 0.5, (e[1] - e[3]) * 0.5];
    let c = ((e[0] + e[4] + e[8] - 1.0) * 0.5).clamp(-1.0, 1.0); // NaN stays NaN, as C's two tests
    let n = sqrt(dot3(&s, &s));
    let theta = atan2(n, c);
    let k = if n > 1e-12 { theta / n } else { 1.0 };
    [s[0] * k, s[1] * k, s[2] * k]
}

/// predict_exp: the rotation of a rotation vector (Rodrigues; first order below 1e-12 rad).
pub fn exp(w: &[f64; 3]) -> [f64; 9] {
    let theta = sqrt(dot3(w, w));
    if theta < 1e-12 {
        return [1.0, w[2], -w[1], -w[2], 1.0, w[0], w[1], -w[0], 1.0];
    }
    let k = [w[0] / theta, w[1] / theta, w[2] / theta];
    let c = cos(theta);
    let s = sin(theta);
    let v = 1.0 - c;
    // Row i: the local basis vector e_i rotated by theta about k.
    [
        c + k[0] * k[0] * v,
        k[2] * s + k[0] * k[1] * v,
        -k[1] * s + k[0] * k[2] * v,
        -k[2] * s + k[1] * k[0] * v,
        c + k[1] * k[1] * v,
        k[0] * s + k[1] * k[2] * v,
        k[1] * s + k[2] * k[0] * v,
        -k[0] * s + k[2] * k[1] * v,
        c + k[2] * k[2] * v,
    ]
}

/// predict_cross: a x b.
pub fn cross(a: &[f64], b: &[f64]) -> [f64; 3] {
    [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
}

/// predict_orthonormalize: Gram-Schmidt from z (forward) and y (up); x keeps the basis' handedness.
pub fn orthonormalize(r: &mut [f64; 9]) {
    let c = cross(&r[3..6], &r[6..9]);
    let handed = if dot3(&r[0..3], &c) < 0.0 { -1.0 } else { 1.0 };
    let n = sqrt(dot3(&r[6..9], &r[6..9]));
    for i in 0..3 {
        r[6 + i] /= n;
    }
    let d = dot3(&r[3..6], &r[6..9]);
    for i in 0..3 {
        r[3 + i] -= d * r[6 + i];
    }
    let n = sqrt(dot3(&r[3..6], &r[3..6]));
    for i in 0..3 {
        r[3 + i] /= n;
    }
    let c = cross(&r[3..6], &r[6..9]);
    for i in 0..3 {
        r[i] = handed * c[i];
    }
}

/// predict_angle: the angle between two rotations.
pub fn angle(a: &[f64; 9], b: &[f64; 9]) -> f64 {
    let w = log(&mul_transposed(a, b));
    sqrt(dot3(&w, &w))
}
