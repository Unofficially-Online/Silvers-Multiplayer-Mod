//! Does the render walk's pose block hold the simulated pose (sample.h's predict_view_deviation, predict_view_check,
//! predict_floats)? The present mode's precondition, counted per slot every tick (UI thread, slot 6).
use x4::math::fabs;

use super::types::{Pose, Slot, VIEW_POSITION, VIEW_ROTATION};
use super::view_read;

/// A difference past this is NaN's stand-in.
const DEVIATION_CAP: f64 = 1e30;

/// predict_view_deviation: the largest difference between a pose block's xyz and `xyz`: [0] the position row,
/// [1] the rotation rows.
pub fn deviation(block: &[f32; 16], xyz: &[f32; 12]) -> [f64; 2] {
    let mut deviation = [0.0; 2];
    for i in 0..4 {
        for j in 0..3 {
            let mut d = fabs(f64::from(block[4 * i + j]) - f64::from(xyz[3 * i + j]));
            if d.is_nan() || d > DEVIATION_CAP {
                d = DEVIATION_CAP; // C's !(d <= 1e30)
            }
            let row = usize::from(i != 0);
            if d > deviation[row] {
                deviation[row] = d;
            }
        }
    }
    deviation
}

/// predict_view_check: whether `object`'s published pose block holds `sim` under the parent `frame`; counts the
/// answer into `p`.
pub fn check(p: &mut Slot, object: x4::Address, sim: &[f32; 12], frame: u64) -> bool {
    let mut b = [0f32; 16];
    let Some(view) =
        view_read::block(object).filter(|view| !view.block.is_null() && view.block.read_slice(&mut b))
    else {
        p.view_missing += 1;
        return false;
    };
    if view.parent != frame {
        p.view_parent += 1;
        return false;
    }
    if view.block == view.other {
        p.view_shared += 1;
        return false;
    }
    let deviation = deviation(&b, sim);
    if deviation[0] > p.view_deviation {
        p.view_deviation = deviation[0];
    }
    if deviation[0] > VIEW_POSITION || deviation[1] > VIEW_ROTATION {
        p.view_mismatch += 1;
        return false;
    }
    p.view_ok += 1;
    true
}

/// predict_floats: a pose as the 12 floats of a pose block's xyz (place, then the rotation rows; narrowed as C's
/// casts).
pub fn floats(pose: &Pose) -> [f32; 12] {
    let mut out = [0f32; 12];
    for i in 0..3 {
        out[i] = pose.p[i] as f32;
        for j in 0..3 {
            out[3 * (i + 1) + j] = pose.r[3 * i + j] as f32;
        }
    }
    out
}
