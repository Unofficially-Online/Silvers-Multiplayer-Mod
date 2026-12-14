//! Integer geometry for the claim checks: the same result on every client. Values stay below 2^62.
use super::types::{POINT_UNIT_MM, Target};

/// Target-local point (1/8 m) to world millimetres: position + sum(local * row), rounded half away from zero.
pub fn world_point(target: &Target, point: &[i16; 3]) -> [i64; 3] {
    let mut out = [0i64; 3];
    for (k, world) in out.iter_mut().enumerate() {
        let mut sum = 0i64;
        for (j, local) in point.iter().enumerate() {
            sum += i64::from(*local) * POINT_UNIT_MM * i64::from(target.rows[3 * j + k]);
        }
        let half = 1i64 << 29;
        *world = target.position[k] + if sum >= 0 { (sum + half) >> 30 } else { -((-sum + half) >> 30) };
    }
    out
}

/// The sum of the absolute values (the L1 norm, an upper bound of the Euclidean one).
pub fn norm1(v: &[i64; 3]) -> i64 {
    let mut n = 0i64;
    for x in v {
        n += if *x < 0 { -*x } else { *x };
    }
    n
}

/// Check the bound before reading either point, keeping squared distances below 2^62.
pub fn valid_bound(bound: i64) -> bool {
    (0..=(1i64 << 30)).contains(&bound)
}

/// Compare the squared distance with the squared bound.
pub fn within(a: &[i64; 3], b: &[i64; 3], bound: i64) -> bool {
    let mut sum = 0i64;
    if !valid_bound(bound) {
        return false;
    }
    for i in 0..3 {
        let mut d = a[i] - b[i];
        if d < 0 {
            d = -d;
        }
        if d > bound {
            return false;
        }
        sum += d * d;
    }
    sum <= bound * bound
}
