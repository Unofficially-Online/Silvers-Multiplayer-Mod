//! Heading extraction, rotation residuals and the turn angle up to and including a half turn.
use x4::math::{atan2, sqrt};

use super::types::{Matrix, TOLERANCE};

/// A rotation about the vertical axis from a unit horizontal direction.
fn vertical(x: f64, z: f64) -> Matrix {
    [z, 0.0, -x, 0.0, 1.0, 0.0, x, 0.0, z]
}

/// Normalise the forward row in the horizontal plane unless it is nearly vertical.
pub fn heading(r: &Matrix) -> Option<Matrix> {
    let (x, z) = (r[6], r[8]);
    let n = sqrt(x * x + z * z);
    (n > 1e-3).then(|| vertical(x / n, z / n))
}

/// Recognise a pure yaw within tolerance and reconstruct the exact vertical rotation.
pub fn yaw_frame(f: &Matrix) -> Option<Matrix> {
    if !(f[1].abs() <= TOLERANCE
        && f[3].abs() <= TOLERANCE
        && f[5].abs() <= TOLERANCE
        && f[7].abs() <= TOLERANCE
        && (f[4] - 1.0).abs() <= TOLERANCE
        && (f[0] - f[8]).abs() <= TOLERANCE
        && (f[2] + f[6]).abs() <= TOLERANCE)
    {
        return None;
    }
    let z = (f[0] + f[8]) / 2.0;
    let x = (f[6] - f[2]) / 2.0;
    let n = sqrt(x * x + z * z);
    ((n - 1.0).abs() <= TOLERANCE).then(|| vertical(x / n, z / n))
}

/// Multiply the transpose of the first frame by the second.
pub fn relative(a: &Matrix, b: &Matrix) -> Matrix {
    core::array::from_fn(|k| {
        let (i, j) = (k / 3, k % 3);
        a[i] * b[j] + a[3 + i] * b[3 + j] + a[6 + i] * b[6 + j]
    })
}

/// Use both sine and cosine so opposite headings cannot pass the turn limit.
pub fn angle(a: &Matrix, b: &Matrix) -> f64 {
    let e = relative(a, b);
    let x = (e[5] - e[7]) * 0.5;
    let y = (e[6] - e[2]) * 0.5;
    let z = (e[1] - e[3]) * 0.5;
    atan2(sqrt(x * x + y * y + z * z), (e[0] + e[4] + e[8] - 1.0) * 0.5)
}

/// Greatest element difference, preserving C's replacement on an unordered comparison.
pub fn difference(a: &Matrix, b: &Matrix) -> f64 {
    let mut maximum = 0.0;
    for i in 0..9 {
        let difference = (a[i] - b[i]).abs();
        if difference <= maximum {
            continue;
        }
        maximum = difference;
    }
    maximum
}
