//! The displayed pose of a predicted slot at a display offset (steps from this tick), and the HUD's offset: the
//! mean of the offsets slot 10 drew with during the last step (presentation/ui/own_predict_hud.h aims there).
use core::ffi::c_uint;

use x4::math;

use super::c_api;
use super::slot::Pose;
use super::state::STATE;

/// The displayed pose of `slot` (1-based) at `offset` steps from step `tick` (-1..`limit`): the shown pose moved
/// at its last rates, the correction decayed by the offset (C's opred_display_pose_of); false without one.
pub fn pose_of(slot: c_uint, offset: f64, out: &mut [f32; 12], tick: u64, limit: f64) -> bool {
    if STATE.arming.armed.get() == 0 || slot < 1 || slot > c_api::slot_count() {
        return false;
    }
    let i = slot as usize - 1;
    let shown = STATE.slots.with_mut(|slots| {
        let p = &slots[i];
        (p.enabled != 0 && p.ready != 0 && p.display_tick == tick).then_some((
            p.shown,
            p.end,
            p.end_rates,
            p.correction,
            p.band,
        ))
    });
    let Some((shown, end, end_rates, correction, band)) = shown else {
        return false;
    };
    if !offset.is_finite() || offset == 0.0 {
        *out = shown;
        return true;
    }
    let mut offset = offset;
    if offset < -1.0 {
        offset = -1.0;
    }
    if offset > limit {
        offset = limit;
    }
    let mut moved: Pose = end;
    let mut c = correction;
    c_api::advance(&mut moved, &end_rates, offset * c_api::tick_dt());
    let tau_ms = STATE.arming.tau_ms.get();
    let lambda = if tau_ms != 0 {
        math::exp(-1000.0 * offset * c_api::tick_dt() / f64::from(tau_ms))
    } else if offset > 0.0 {
        0.0
    } else {
        1.0
    };
    for k in 0..3 {
        c.p[k] *= lambda;
        c.r[k] *= lambda;
    }
    super::corrections_compute::ramp(&mut c, &band, offset);
    let mut display = Pose::ZERO;
    c_api::offset_apply(&moved, &c, &mut display);
    c_api::floats_of(&display, out);
    true
}

/// The displayed pose of `slot` at `offset` steps from this step, up to one step ahead (C's opred_display_pose).
pub fn pose(slot: c_uint, offset: f64, out: &mut [f32; 12]) -> bool {
    pose_of(slot, offset, out, c_api::stats_issued(), 1.0)
}

/// Notes slot 10's display offset of this frame; at a new step the last step's mean is folded into the HUD's
/// (C's opred_offset_note).
pub fn offset_note(offset: f64) {
    let mean = &STATE.offset;
    if mean.tick.get() != c_api::stats_issued() {
        if mean.count.get() != 0 {
            mean.mean.set(0.5 * mean.mean.get() + 0.5 * (mean.sum.get() / f64::from(mean.count.get())));
        }
        mean.tick.set(c_api::stats_issued());
        mean.sum.set(0.0);
        mean.count.set(0);
    }
    if offset.is_finite() && (-1.0..=1.0).contains(&offset) {
        mean.sum.set(mean.sum.get() + offset);
        mean.count.bump();
    }
}

/// Where the HUD's projections aim: the mean display offset, -1..1, 0 when not finite (C's opred_hud_offset).
pub fn hud_offset() -> f64 {
    let mean = STATE.offset.mean.get();
    // C's two compares; a finite mean: the same answers as clamp.
    if !mean.is_finite() { 0.0 } else { mean.clamp(-1.0, 1.0) }
}
