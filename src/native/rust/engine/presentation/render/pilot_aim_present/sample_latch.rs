//! This client's latest aim as captured by pilot_aim, and whether it is fresh enough to show.
use super::state::STATE;
use super::types::SAMPLE_AGE_TICKS;
use super::{c_api, sample_compute};

/// This client's own slot (a test's override first; paimp_own).
pub fn own() -> u32 {
    match STATE.own_override.get() {
        Some(own) => own(),
        None => c_api::paim_own_slot(),
    }
}

/// The capture (paim_take) of this client's own slot: its latest aim, as sampled (paimp_note_sample).
pub fn note_sample(slot: u32, aim: [f32; 3], steer: u8) {
    if !STATE.armed.is_set() || slot != own() {
        return;
    }
    let mut sample = STATE.sample.get();
    sample.point = aim;
    sample.now = aim;
    STATE.sample.set(sample);
    // C reads the ray into the sample itself, then sets the flag from it.
    let mut ray = sample.ray;
    let ray_ok = c_api::paim_script_on() == 0 && sample_compute::ray(slot, &mut ray);
    let mut sample = STATE.sample.get();
    sample.ray = ray;
    sample.ray_ok = i32::from(ray_ok);
    sample.steer = steer;
    sample.tick = c_api::stats_issued();
    sample.valid = 1;
    STATE.sample.set(sample);
    STATE.samples.set(STATE.samples.get().wrapping_add(1));
}

/// A sample taken, not ahead of the tick and at most SAMPLE_AGE_TICKS old (paimp_fresh).
pub fn fresh() -> bool {
    let sample = STATE.sample.get();
    let issued = c_api::stats_issued();
    sample.valid != 0 && sample.tick <= issued && issued - sample.tick <= SAMPLE_AGE_TICKS
}
