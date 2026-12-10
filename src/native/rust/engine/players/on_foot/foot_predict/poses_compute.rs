//! Vectors and poses (C's foot_predict/math.h): every operation in C's order and width.
use x4::math::{asin, atan2, cos, sin, sqrt};

use super::c_api;
use super::types::Pose;

/// The three components of row `i` (0: right, 1: up, 2: forward) of a rotation.
pub fn row_of(r: &[f64; 9], i: usize) -> [f64; 3] {
    [r[3 * i], r[3 * i + 1], r[3 * i + 2]]
}

/// a . b
pub fn dot(a: &[f64; 3], b: &[f64; 3]) -> f64 {
    a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
}

/// a - b
pub fn minus(a: &[f64; 3], b: &[f64; 3]) -> [f64; 3] {
    [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
}

/// v times k
pub fn scaled(v: &[f64; 3], k: f64) -> [f64; 3] {
    [v[0] * k, v[1] * k, v[2] * k]
}

/// v without its part along the unit axis u (what lies in the floor's plane when u is up).
pub fn flat(v: &[f64; 3], u: &[f64; 3]) -> [f64; 3] {
    let along = dot(v, u);
    [v[0] - along * u[0], v[1] - along * u[1], v[2] - along * u[2]]
}

/// a x b
pub fn cross(a: &[f64; 3], b: &[f64; 3]) -> [f64; 3] {
    [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
}

/// v made unit length; false (v unchanged) when shorter than 1e-9 or not a number.
pub fn unit(v: &mut [f64; 3]) -> bool {
    let n = sqrt(dot(v, v));
    if !(n > 1e-9) {
        return false;
    }
    for x in v.iter_mut() {
        *x /= n;
    }
    true
}

/// |a - b|
pub fn distance(a: &[f64; 3], b: &[f64; 3]) -> f64 {
    let d = [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
    sqrt(dot(&d, &d))
}

/// v turned about the unit axis by angle (right hand).
pub fn turn(v: &[f64; 3], axis: &[f64; 3], angle: f64) -> [f64; 3] {
    let c = cos(angle);
    let s = sin(angle);
    let d = dot(axis, v);
    let k = cross(axis, v);
    let mut t = [0.0; 3];
    for i in 0..3 {
        t[i] = v[i] * c + k[i] * s + axis[i] * d * (1.0 - c);
    }
    t
}

/// Every row of the pose's rotation turned about the unit axis by angle.
pub fn turn_rows(x: &mut Pose, axis: &[f64; 3], angle: f64) {
    for i in 0..3 {
        let turned = turn(&row_of(&x.r, i), axis, angle);
        x.r[3 * i..3 * i + 3].copy_from_slice(&turned);
    }
}

/// The room's up (y) square to the camera's right axis (row 0): the axis the walk turns about.
pub fn up_of(x: &Pose) -> [f64; 3] {
    let mut right = row_of(&x.r, 0);
    let mut u = [0.0, 1.0, 0.0];
    if !unit(&mut right) {
        return u;
    }
    for i in 0..3 {
        u[i] -= right[1] * right[i];
    }
    if !unit(&mut u) {
        u = [0.0, 1.0, 0.0];
    }
    u
}

/// The forward row's elevation over the floor (rad).
pub fn pitch(x: &Pose, u: &[f64; 3]) -> f64 {
    let mut d = dot(&row_of(&x.r, 2), u);
    d = if d > 1.0 {
        1.0
    } else if d < -1.0 {
        -1.0
    } else {
        d
    };
    asin(d)
}

/// The yaw of b against a about u (the right axes in the floor's plane).
pub fn yaw(a: &Pose, b: &Pose, u: &[f64; 3]) -> f64 {
    let mut ra = [0.0; 3];
    let mut rb = [0.0; 3];
    let a0 = row_of(&a.r, 0);
    let b0 = row_of(&b.r, 0);
    for i in 0..3 {
        ra[i] = a.r[i] - dot(&a0, u) * u[i];
        rb[i] = b.r[i] - dot(&b0, u) * u[i];
    }
    let c = cross(&ra, &rb);
    atan2(dot(u, &c), dot(&ra, &rb))
}

/// The pitch changed by d about the camera's right axis: the forward row's elevation over the floor grows by d.
pub fn pitch_by(x: &mut Pose, u: &[f64; 3], d: f64) {
    let mut axis = row_of(&x.r, 0);
    if d == 0.0 || !unit(&mut axis) {
        return;
    }
    let c = cross(&axis, &row_of(&x.r, 2));
    turn_rows(x, &axis, if dot(&c, u) >= 0.0 { d } else { -d });
}

/// The heading in the floor's plane: forward h and right rt (rt left as is when h is too short).
pub fn axes(x: &Pose, u: &[f64; 3], h: &mut [f64; 3], rt: &mut [f64; 3]) -> bool {
    let forward = row_of(&x.r, 2);
    let right = row_of(&x.r, 0);
    for i in 0..3 {
        h[i] = x.r[6 + i] - dot(&forward, u) * u[i];
        rt[i] = x.r[i] - dot(&right, u) * u[i];
    }
    unit(h) && unit(rt)
}

/// a advanced by f along its motion to b (f = 1: b; past 1 on along it).
pub fn between(a: &Pose, b: &Pose, f: f64) -> Pose {
    let mut dp = [0.0; 3];
    let mut w = [0.0; 3];
    c_api::motion_of(a, b, &mut dp, &mut w);
    let mut out = Pose::ZERO;
    c_api::advance(a, &dp, &w, f, &mut out);
    out
}
