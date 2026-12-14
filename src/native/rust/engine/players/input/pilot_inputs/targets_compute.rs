//! Translate the six Steering requests in single precision with the driven ship's limits.
use super::types::{BOOST, Record, TRAVEL};

/// Recover the fraction of a limit represented by a signed Q15 control.
pub fn axis(q: i16) -> f32 {
    f32::from(q) / 32767.0
}

/// The second word is unused. Only the reverse limit may be negative.
pub fn limits_valid(limits: &[f32; 8]) -> bool {
    [0, 2, 3, 4, 5, 6, 7].into_iter().all(|i| limits[i].is_finite())
        && [0, 3, 4, 5, 6, 7].into_iter().all(|i| limits[i] >= 0.0)
}

/// Boost and travel force full forward. Every other request leaves the optional flag unchanged.
pub fn target(record: &Record, limits: &[f32; 8], group: u32, index: u32, forced: impl FnOnce()) -> f32 {
    if group == 0 {
        let (value, limit) = [(3, 6), (4, 5), (5, 7)][index as usize];
        return axis(record.q[value]) * limits[limit];
    }
    match index {
        0 => axis(record.q[0]) * limits[3],
        1 => axis(record.q[1]) * limits[4],
        _ => {
            let mut z = axis(record.q[2]);
            if record.mode & (BOOST | TRAVEL) != 0 {
                z = 1.0;
                forced();
            }
            if z >= 0.0 { z * limits[0] } else { z * x4::math::fabsf(limits[2]) }
        }
    }
}
