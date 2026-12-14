//! Owner-side coordinates. Local projection is single precision and rebasing uses double intermediates.
use x4::math;

use super::types::Pose;

/// Project a zone point into the three axes of a ship's bank.
pub fn local(bank: &[f32; 24], point: [f32; 3]) -> [f32; 3] {
    let d = [point[0] - bank[0], point[1] - bank[1], point[2] - bank[2]];
    core::array::from_fn(|j| {
        let k = 4 * (j + 1);
        d[0] * bank[k] + d[1] * bank[k + 1] + d[2] * bank[k + 2]
    })
}

/// Quantize in eighths of a metre with the current rounding mode, excluding the most negative i16.
pub fn quantize(point: [f32; 3]) -> Option<[i16; 3]> {
    let mut result = [0; 3];
    for (i, axis) in point.into_iter().enumerate() {
        let q = axis * 8.0;
        if !q.is_finite() || !(-32767.0..=32767.0).contains(&q) {
            return None;
        }
        result[i] = math::lrintf(q) as i16;
    }
    Some(result)
}

/// Transform through the displayed frame into the body frame without translating a direction.
pub fn rebase(display: &Pose, body: &[f32; 24], input: [f32; 4], direction: bool) -> [f32; 4] {
    let d: [f64; 3] =
        core::array::from_fn(|i| f64::from(input[i]) - if direction { 0.0 } else { display.p[i] });
    let local: [f64; 3] = core::array::from_fn(|j| {
        d[0] * display.r[3 * j] + d[1] * display.r[3 * j + 1] + d[2] * display.r[3 * j + 2]
    });
    let mut out = input;
    for i in 0..3 {
        let position = if direction { 0.0 } else { f64::from(body[i]) };
        out[i] = (position
            + local[0] * f64::from(body[4 + i])
            + local[1] * f64::from(body[8 + i])
            + local[2] * f64::from(body[12 + i])) as f32;
    }
    out
}
