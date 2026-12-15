//! Display smoothing (the correction decays towards the jump's excess over its bands, dropped beyond the snap
//! bounds) and the position lead's cap.
use x4::math;

use super::c_api;
use super::slot::{Offset, Pose};
use super::types::{CAP_STEP_MIN, LEAD_POSITION, SNAP_ANGLE};

/// What of a jump exceeds its band (C's opred_shrink): a smaller jump is shown at once.
fn shrink(v: &mut [f64; 3], band: f64) {
    let n = math::sqrt(c_api::dot3(v, v));
    let k = if n > band { (n - band) / n } else { 0.0 };
    for x in v.iter_mut() {
        *x *= k;
    }
}

/// The smoothing's bands and bounds.
pub struct Bands {
    /// Correction decay per step.
    pub lambda: f64,
    /// The position correction's snap bound (m).
    pub snap_position: f64,
    /// A position jump shown at once below this (m).
    pub band_position: f64,
    /// A rotation jump shown at once below this (rad).
    pub band_angle: f64,
}

/// C = lambda (C + the jump's excess over the bands) (C's opred_smooth); beyond the snap bounds the correction is
/// dropped: true.
pub fn smooth(c: &mut Offset, continuation: &Pose, next: &Pose, bands: &Bands) -> bool {
    let mut e = [0.0; 9];
    let mut w = [0.0; 3];
    let mut d = [0.0; 3];
    c_api::mul_transposed(&continuation.r, &next.r, &mut e);
    c_api::log(&e, &mut w);
    for i in 0..3 {
        d[i] = continuation.p[i] - next.p[i];
    }
    shrink(&mut d, bands.band_position);
    shrink(&mut w, bands.band_angle);
    for i in 0..3 {
        c.p[i] = bands.lambda * (c.p[i] + d[i]);
        c.r[i] = bands.lambda * (c.r[i] + w[i]);
    }
    let position_held = math::sqrt(c_api::dot3(&c.p, &c.p)) <= bands.snap_position;
    let angle_held = math::sqrt(c_api::dot3(&c.r, &c.r)) <= SNAP_ANGLE;
    if !position_held || !angle_held {
        *c = Offset::ZERO;
        return true;
    }
    false
}

/// The jump less the part that survives shrinking. The remainder is drawn over one step.
pub fn band_part(continuation: &Pose, next: &Pose, position: f64, angle: f64) -> Offset {
    let mut e = [0.0; 9];
    let mut jump = Offset::ZERO;
    c_api::mul_transposed(&continuation.r, &next.r, &mut e);
    c_api::log(&e, &mut jump.r);
    for i in 0..3 {
        jump.p[i] = continuation.p[i] - next.p[i];
    }
    let mut excess = jump;
    shrink(&mut excess.p, position);
    shrink(&mut excess.r, angle);
    for i in 0..3 {
        jump.p[i] -= excess.p[i];
        jump.r[i] -= excess.r[i];
    }
    jump
}

/// The last frame before the step has its full correction. By offset zero the band is gone.
pub fn ramp(c: &mut Offset, band: &Offset, offset: f64) {
    if offset < 0.0 {
        for i in 0..3 {
            c.p[i] -= offset * band.p[i];
            c.r[i] -= offset * band.r[i];
        }
    }
}

/// A correction disappears at the step boundary and stays absent during extrapolation.
#[test]
fn band_fades_out_during_interpolation_only() {
    let mut band = Offset::ZERO;
    band.p[0] = 0.3;
    band.r[1] = 0.002;
    for (offset, fraction) in [(-1.0, 1.0), (-0.5, 0.5), (0.0, 0.0), (0.5, 0.0)] {
        let mut c = Offset::ZERO;
        c.p[2] = 0.4;
        ramp(&mut c, &band, offset);
        assert!((c.p[0] - fraction * 0.3).abs() < 1e-12);
        assert!((c.r[1] - fraction * 0.002).abs() < 1e-12);
        assert!((c.p[2] - 0.4).abs() < 1e-12);
    }
}

/// The next cap (C's opred_cap_step): free, it follows the lead (a step above it); near, it comes down to the lead
/// position bound; either way by half a step of the ship's own motion per step, the least move at least.
pub fn cap_step(cap: f64, lead: f64, free: bool, step: f64) -> f64 {
    let mut cap = cap;
    let mut moved = 0.5 * (if step.is_finite() && step > 0.0 { step } else { 0.0 });
    if moved < CAP_STEP_MIN {
        moved = CAP_STEP_MIN;
    }
    if !cap.is_finite() {
        cap = LEAD_POSITION;
    }
    if free {
        let top = (if lead.is_finite() && lead > 0.0 { lead } else { 0.0 }) + moved;
        cap += moved;
        if cap > top {
            cap = top;
        }
        if cap < LEAD_POSITION {
            cap = LEAD_POSITION;
        }
    } else {
        cap -= moved;
        if cap < LEAD_POSITION {
            cap = LEAD_POSITION;
        }
    }
    cap
}

/// The shown pose's position at most `cap` from the simulated one, the turn untouched (C's opred_cap_apply); true
/// when it was shortened.
pub fn cap_apply(shown: &mut Pose, sim: &Pose, cap: f64) -> bool {
    let mut d = [0.0; 3];
    let mut n = 0.0;
    for i in 0..3 {
        d[i] = shown.p[i] - sim.p[i];
        n += d[i] * d[i];
    }
    n = math::sqrt(n);
    let beyond = n > cap;
    if !beyond || !cap.is_finite() || cap < 0.0 {
        return false;
    }
    let k = cap / n;
    for i in 0..3 {
        shown.p[i] = sim.p[i] + d[i] * k;
    }
    true
}
