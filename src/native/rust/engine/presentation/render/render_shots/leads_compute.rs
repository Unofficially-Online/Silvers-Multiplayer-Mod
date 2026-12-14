//! Compare a pilot's drawn pose with the same ship on the display timeline.
use x4::math::exp;

use super::c_api;
use super::types::{BEND_FAR, BEND_LEAD, BEND_LEAD_MAX, BEND_NEAR, PILOT_SLOTS, SNAP_POSITION, TAU, Vector};

/// The live pilot's correction and simulated motion at this frame.
#[derive(Clone, Copy, Default)]
pub struct Lead {
    /// Displacement shown by the prediction layer.
    pub shift: Vector,
    /// Simulated position on the same timeline.
    pub at: Vector,
    /// Motion per step used to get there.
    pub step: Vector,
}

/// Use the displaced pilot only while its own prediction block is still the published block.
pub fn pilot(j: usize, s: f64) -> Option<Lead> {
    let ship = (j < PILOT_SLOTS).then(|| c_api::pilot(j as u32))?;
    let index = j as u32;
    if c_api::prediction_open() == 0
        || ship.is_null()
        || c_api::prediction_slot(index).is_null()
        || c_api::prediction_object(index) != ship
        || c_api::pointer(c_api::view_cache(ship, c_api::bank()))? != c_api::zone()
        || c_api::pointer(c_api::prediction_slot(index))? != c_api::prediction_block(index)
    {
        return None;
    }
    let simulated = c_api::sample_pose(c_api::prediction_saved(index))?;
    if !c_api::finite(&simulated) {
        return None;
    }
    let mut lead = Lead::default();
    if c_api::items_valid() != 0
        && let Some(item) = c_api::display_item(ship)
        && item.motion.get() != 0
        && item.snap.get() == 0
    {
        lead.step = item.dp.get();
    }
    for (i, value) in simulated[..3].iter().enumerate() {
        lead.at[i] = f64::from(*value) + s * lead.step[i];
        lead.shift[i] = f64::from(c_api::pilot_coordinate(index, i as u32)) - lead.at[i];
    }
    (lead.shift.into_iter().all(f64::is_finite) && c_api::norm(&lead.shift) <= SNAP_POSITION).then_some(lead)
}

/// Portion of the displayed ship displacement to apply at the current visual age.
pub fn weight(relative: &Vector, velocity: &Vector, age: f64, lead: f64) -> f64 {
    let speed2 = c_api::dot(velocity, velocity);
    let time = if speed2 > 1e-6 { -c_api::dot(relative, velocity) / speed2 } else { 0.0 };
    if !(speed2 > 1e-6 && age >= 0.0 && time.is_finite() && lead < BEND_LEAD_MAX) {
        return 0.0;
    }
    let part = if time > 0.0 {
        age / (age + time)
    } else if -time <= age {
        1.0
    } else {
        return 0.0;
    };
    let miss = core::array::from_fn(|i| relative[i] + time * velocity[i]);
    let close = (BEND_FAR - c_api::norm(&miss)) / (BEND_FAR - BEND_NEAR);
    let size = (BEND_LEAD_MAX - lead) / (BEND_LEAD_MAX - BEND_LEAD);
    if close > 0.0 {
        part * (if close < 1.0 { close } else { 1.0 }) * (if size < 1.0 { size } else { 1.0 })
    } else {
        0.0
    }
}

/// Configured display tick frequency, falling back to thirty.
fn hz() -> f64 {
    if c_api::tick_hz() != 0 { c_api::tick_hz() as f64 } else { 30.0 }
}

/// The local pilot calculation divides by tick frequency before applying the time constant.
pub fn own_fade(steps: f64) -> f64 {
    let age = steps / hz();
    exp(-(if age > 0.0 { age } else { 0.0 }) / TAU)
}

/// The ahead table's calculation uses the time constant in steps.
pub fn source_fade(steps: f64) -> f64 {
    exp(-(if steps > 0.0 { steps } else { 0.0 }) / (TAU * hz()))
}
