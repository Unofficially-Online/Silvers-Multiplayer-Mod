//! X4's composition of poses, the identity, rigid seats and the seat delta D (pure arithmetic, C's order).
use super::state::STATE;
use super::types::{Pose, RIGID, SAME_ROTATION, SAME_TRANSLATION};

/// X4's composition of PosRots: the child's pose in the parent's frame, all four lanes as X4's SSE code
/// computes them (peye_compose).
pub fn compose(child: &Pose, parent: &Pose) -> Pose {
    let mut r = [0.0f32; 16];
    for j in 0..4 {
        let (x, y, z) = if j < 3 { (child[0], child[1], child[2]) } else { (child[3], child[3], child[3]) };
        r[j] = x * parent[4 + j] + y * parent[8 + j] + z * parent[12 + j] + parent[j];
    }
    for i in 1..4 {
        for j in 0..4 {
            r[4 * i + j] = child[4 * i] * parent[4 + j]
                + child[4 * i + 1] * parent[8 + j]
                + child[4 * i + 2] * parent[12 + j];
        }
    }
    r
}

/// The identity PosRot: no translation, unit rows, zero w lanes (peye_identity).
pub fn identity() -> Pose {
    let mut m = [0.0f32; 16];
    m[4] = 1.0;
    m[9] = 1.0;
    m[14] = 1.0;
    m
}

/// A pose with D applied (or slot k's seat itself in seat mode); the w lanes stay the pose's own (peye_apply).
pub fn apply(pose: &Pose) -> Pose {
    let mut r =
        if STATE.seat_mode.is_set() { STATE.seat_pose.get() } else { compose(pose, &STATE.delta.get()) };
    for i in 0..4 {
        r[4 * i + 3] = pose[4 * i + 3];
    }
    r
}

/// A seat as X4 returns it: finite, orthonormal rows (peye_rigid).
pub fn rigid(s: &Pose) -> bool {
    if s.iter().any(|value| !value.is_finite()) {
        return false;
    }
    for a in 1..4 {
        for b in 1..4 {
            let mut dot = 0.0f64;
            for k in 0..3 {
                dot += f64::from(s[4 * a + k]) * f64::from(s[4 * b + k]);
            }
            if (dot - if a == b { 1.0 } else { 0.0 }).abs() > RIGID {
                return false;
            }
        }
    }
    true
}

/// D = slot k's seat after the inverse of slot 1's (row vectors: v*R1^T*Rk + (Tk - T1*R1^T*Rk)) into `d`; true
/// when it moves the eye, false when it is the same seat (D then the identity) (peye_delta_from).
pub fn delta_from(s1: &Pose, sk: &Pose, d: &mut Pose) -> bool {
    let mut r1 = [[0.0f64; 3]; 3];
    let mut rk = [[0.0f64; 3]; 3];
    let mut t1 = [0.0f64; 3];
    let mut tk = [0.0f64; 3];
    let mut dr = [[0.0f64; 3]; 3];
    let mut it = [0.0f64; 3];
    let mut dt = [0.0f64; 3];
    let mut moves = false;
    for i in 0..3 {
        t1[i] = f64::from(s1[i]);
        tk[i] = f64::from(sk[i]);
        for k in 0..3 {
            r1[i][k] = f64::from(s1[4 * (i + 1) + k]);
            rk[i][k] = f64::from(sk[4 * (i + 1) + k]);
        }
    }
    for j in 0..3 {
        it[j] = -(t1[0] * r1[j][0] + t1[1] * r1[j][1] + t1[2] * r1[j][2]); // -T1*R1^T
    }
    for i in 0..3 {
        for j in 0..3 {
            dr[i][j] = r1[0][i] * rk[0][j] + r1[1][i] * rk[1][j] + r1[2][i] * rk[2][j];
        }
    }
    for j in 0..3 {
        dt[j] = it[0] * rk[0][j] + it[1] * rk[1][j] + it[2] * rk[2][j] + tk[j];
    }
    *d = [0.0; 16];
    for j in 0..3 {
        d[j] = dt[j] as f32;
        if dt[j].abs() > SAME_TRANSLATION {
            moves = true;
        }
        for i in 0..3 {
            d[4 * (i + 1) + j] = dr[i][j] as f32;
            if (dr[i][j] - if i == j { 1.0 } else { 0.0 }).abs() > SAME_ROTATION {
                moves = true;
            }
        }
    }
    if !moves {
        *d = identity();
    }
    moves
}
