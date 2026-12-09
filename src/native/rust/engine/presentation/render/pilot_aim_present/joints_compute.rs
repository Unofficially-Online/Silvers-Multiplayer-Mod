//! The joints that point the muzzle at the aim: damped Gauss-Newton on X4's own forward kinematics (the value
//! slot answers the trial values from the table while the muzzle is read). f32 throughout, in C's order.
use x4::math::sqrtf;
use x4::{Address, c::Opaque};

use super::c_api::{self, dot};
use super::state::STATE;
use super::types::{CONVERGED, DAMPING, ITERATIONS, JOINTS, STEP};

/// A 4x4 transform as X4 lays it out (rows: offset, x, y, z).
pub type Frame = [f32; 16];

/// Row `row` (0 offset, 1..3 the axes) of a frame.
fn row(m: &Frame, row: usize) -> [f32; 3] {
    [m[4 * row], m[4 * row + 1], m[4 * row + 2]]
}

/// The muzzle frame of gun `g` with the trial values `v` (written into the table first) (paimp_fk).
pub fn fk(g: usize, v: &[f32; JOINTS], m: &mut Frame) -> bool {
    let mut gun = STATE.guns.at(g);
    let count = gun.count as usize;
    for (joint, value) in gun.j.iter_mut().zip(v).take(count) {
        joint.value = *value;
    }
    STATE.guns.set_at(g, gun);
    *m = [0.0; 16];
    if !c_api::muzzle(gun.gun, m) {
        return false;
    }
    m.iter().all(|x| x.is_finite())
}

/// The barrel's error against the aim (gun frame): the muzzle's x and y rows on the unit direction to the aim;
/// false off behind; `r` untouched when the aim is on the muzzle (paimp_residual).
pub fn residual(m: &Frame, aim: &[f32; 3], r: &mut [f32; 2]) -> bool {
    let mut d = [aim[0] - m[0], aim[1] - m[1], aim[2] - m[2]];
    let n2 = dot(&d, &d);
    if n2.is_nan() || n2 <= 1e-6 {
        return false;
    }
    let inv = 1.0f32 / sqrtf(n2);
    for x in &mut d {
        *x *= inv;
    }
    r[0] = dot(&row(m, 1), &d);
    r[1] = dot(&row(m, 2), &d);
    dot(&row(m, 3), &d) > 0.0
}

/// Small symmetric positive system (n <= JOINTS) by Gaussian elimination with partial pivots: true solved, the
/// answer in `b` (paimp_solve).
pub fn solve(a: &mut [[f32; JOINTS]; JOINTS], b: &mut [f32; JOINTS], n: usize) -> bool {
    for c in 0..n {
        let mut p = c;
        for r in c + 1..n {
            if a[r][c].abs() > a[p][c].abs() {
                p = r;
            }
        }
        if a[p][c].is_nan() || a[p][c].abs() <= 1e-12 {
            return false;
        }
        if p != c {
            a.swap(c, p);
            b.swap(c, p);
        }
        for r in c + 1..n {
            let f = a[r][c] / a[c][c];
            let pivot = a[c];
            for (x, p) in a[r][c..n].iter_mut().zip(&pivot[c..n]) {
                *x -= f * p;
            }
            b[r] -= f * b[c];
        }
    }
    for c in (0..n).rev() {
        let mut x = b[c];
        for k in c + 1..n {
            x -= a[c][k] * b[k];
        }
        b[c] = x / a[c][c];
    }
    true
}

/// The residual's length (C's `sqrtf(r[0] * r[0] + r[1] * r[1])`).
fn length(r: &[f32; 2]) -> f32 {
    sqrtf(r[0] * r[0] + r[1] * r[1])
}

/// The joints of gun `g` that point the muzzle at `aim` (gun frame) inside their limits: true with the values in
/// the table (converged, or held at a limit), false not solved (the values back at the simulation's) (paimp_ik).
pub fn ik(g: usize, aim: &[f32; 3]) -> bool {
    let n = STATE.guns.at(g).count as usize;
    let mut v = [0.0f32; JOINTS];
    let mut m: Frame = [0.0; 16];
    let mut r = [0.0f32; 2];
    let mut best: f32;
    let mut clamped = false;
    for (k, value) in v.iter_mut().enumerate().take(n) {
        *value = STATE.guns.at(g).j[k].sim;
    }
    for _ in 0..ITERATIONS {
        if !fk(g, &v, &mut m) || !residual(&m, aim, &mut r) {
            break;
        }
        best = length(&r);
        if best < CONVERGED {
            break;
        }
        let mut jac = [[0.0f32; JOINTS]; 2];
        let mut a = [[0.0f32; JOINTS]; JOINTS];
        let mut b = [0.0f32; JOINTS];
        for k in 0..n {
            let mut w = v;
            let mut mk: Frame = [0.0; 16];
            let mut rk = r;
            if STATE.guns.at(g).j[k].rotates() {
                w[k] += STEP;
                if !fk(g, &w, &mut mk) || !residual(&mk, aim, &mut rk) {
                    rk = r;
                }
            }
            jac[0][k] = (rk[0] - r[0]) / STEP;
            jac[1][k] = (rk[1] - r[1]) / STEP;
        }
        for p in 0..n {
            b[p] = -(jac[0][p] * r[0] + jac[1][p] * r[1]);
            for q in 0..n {
                a[p][q] = jac[0][p] * jac[0][q] + jac[1][p] * jac[1][q] + if p == q { DAMPING } else { 0.0 };
            }
        }
        if !solve(&mut a, &mut b, n) {
            break;
        }
        clamped = false;
        for k in 0..n {
            let joint = STATE.guns.at(g).j[k];
            if !joint.rotates() {
                continue;
            }
            let mut x = v[k] + b[k];
            if x < joint.lo {
                x = joint.lo;
                clamped = true;
            }
            if x > joint.hi {
                x = joint.hi;
                clamped = true;
            }
            v[k] = x;
        }
    }
    best = if fk(g, &v, &mut m) && residual(&m, aim, &mut r) { length(&r) } else { -1.0 };
    STATE.last_error.set(best);
    let mut gun = STATE.guns.at(g);
    if best.is_nan() || best < 0.0 || (!clamped && best > CONVERGED * 10.0) {
        for k in 0..n {
            gun.j[k].value = gun.j[k].sim;
        }
        STATE.guns.set_at(g, gun);
        return false;
    }
    if clamped {
        STATE.clamped.set(STATE.clamped.get().wrapping_add(1));
    }
    for (joint, value) in gun.j.iter_mut().zip(v).take(n) {
        joint.value = value;
    }
    STATE.guns.set_at(g, gun);
    true
}

/// The aim (space) into the gun's frame: the transpose of its axes (orthonormal) on the offset; None not finite
/// (paimp_to_gun).
pub fn to_gun(gun: Address, space: Opaque, at: &[f32; 3]) -> Option<[f32; 3]> {
    let t = c_api::transform(gun, space);
    let d = [at[0] - t[0], at[1] - t[1], at[2] - t[2]];
    let out = [dot(&d, &row(&t, 1)), dot(&d, &row(&t, 2)), dot(&d, &row(&t, 3))];
    (out[0].is_finite() && out[1].is_finite() && out[2].is_finite()).then_some(out)
}
