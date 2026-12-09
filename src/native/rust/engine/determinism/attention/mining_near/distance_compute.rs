//! The squared distance of a view point from the searched position in the frame's rows, and the near test
//! (rc_mining_dist2, rc_mining_is_near): f32, every operation in C's order.
use super::types::NEAR_SQUARED;

/// The view point's offset from the frame, in the frame's rows, minus `pos`, squared. `frame` and `view` are
/// transforms into the cluster (a translation, then three rows).
pub fn distance_squared(frame: &[f32; 16], view: &[f32; 16], pos: &[f32; 3]) -> f32 {
    let dx = view[0] - frame[0];
    let dy = view[1] - frame[1];
    let dz = view[2] - frame[2];
    let lx = dx * frame[4] + dy * frame[5] + dz * frame[6] - pos[0];
    let ly = dx * frame[8] + dy * frame[9] + dz * frame[10] - pos[1];
    let lz = dx * frame[12] + dy * frame[13] + dz * frame[14] - pos[2];
    lx * lx + ly * ly + lz * lz
}

/// The smallest squared distance `best` (negative: no candidate) lies within 50 km.
pub fn is_near(best: f32) -> bool {
    (0.0..NEAR_SQUARED).contains(&best)
}
