//! Arming: every count and the model from zero, the own slot, the row period and whether own_predict's command path
//! takes the predicted throttle.
use x4::CText;

use super::c_api;
use super::fits_compute::reset;
use super::pins_verify::pins;
use super::state::STATE;
use super::types::{
    Answer, Bank, CHANNELS, FIT_DIMS, FITS, Fit, GRACE_START_TICKS, Held, Level, MOTION_WHYS, Observation,
    PILOT_SLOTS, RING, Response,
};

/// Every count and the model from zero (othr_clear).
pub fn clear() {
    let m = &STATE.model;
    let mut fits = [Fit::ZEROED; FITS];
    for (i, fit) in fits.iter_mut().enumerate() {
        *fit = reset(FIT_DIMS[i]);
    }
    m.fits.set(fits);
    m.held.set(Held::ZEROED);
    m.held_tick.set(0);
    m.prev.set(Bank::ZEROED);
    m.prev_tick.set(0);
    m.prev_valid.set(0);
    m.observations.set([Observation::default(); RING]);
    m.levels.set([[Level::default(); RING]; CHANNELS]);
    m.refused_at.set([0; CHANNELS]);
    m.refused_state.set([0; CHANNELS]);
    m.grace_ticks.set(GRACE_START_TICKS);
    m.lag_max_ticks.set(0);
    STATE.shown.dt_s.set(0.0);
    STATE.shown.last_now_s.set(0.0);
    m.slope.set([0.0; 4]);
    m.slope_known.set([0; 4]);
    m.smooth_err.set(0.0);
    m.motion_err.set(0.0);
    m.seen_tick.set(0);
    m.smooth_samples.set(0);
    m.motion_samples.set(0);
    m.order.set([0; 2]);
    c_api::hook_counts_clear();
    let c = &STATE.counts;
    c.motion_why.set([0; MOTION_WHYS]);
    c.calls.set(0);
    c.adjusted.set(0);
    c.outside.set(0);
    c.stale.set(0);
    c.frames.set(0);
    c.partial.set(0);
    c.abstains.set([0; 6]);
    c.confirmed.set([0; CHANNELS]);
    c.refused.set([0; CHANNELS]);
    c.unseen.set([0; CHANNELS]);
    c.motion_paths.set(0);
    c.motion_refused.set(0);
    c.rows_written.set(0);
    STATE.shown.last.set(Answer::ZEROED);
    STATE.shown.response.set(Response::ZEROED);
    STATE.shown.resp_opened.set(0);
    STATE.shown.resp_led.set(0);
}

/// Arms with a row every `rows` ticks (0 none) and the motion path when `motion`; after own_predict('present');
/// an identical rerun succeeds; false with `why` (othr_arm).
pub fn arm(rows: u32, motion: i32, why: &mut CText) -> bool {
    *why = CText::of(c"-");
    let a = &STATE.arming;
    if a.armed.is_set() {
        if rows == a.rows.get() && i32::from(motion != 0) == a.motion.raw() && c_api::stats_active() != 0 {
            return true;
        }
        *why = CText::of(c"armed_differently");
        return false;
    }
    if c_api::opred_armed() == 0 || c_api::opred_presents() == 0 {
        *why = CText::of(c"own_predict_present");
        return false;
    }
    let slot = c_api::stats_slot();
    if c_api::stats_active() == 0
        || slot < 1
        || slot > c_api::pilot_slot_count()
        || slot > PILOT_SLOTS
        || c_api::opred_own(slot) == 0
        || c_api::opred_enabled(slot) == 0
    {
        *why = CText::of(c"own_slot");
        return false;
    }
    if !pins() {
        *why = CText::of(c"pins");
        return false;
    }
    clear();
    a.slot.set(c_api::stats_slot());
    a.rows.set(rows);
    a.motion.set(motion != 0);
    c_api::motion_path_set(a.motion.is_set());
    a.armed.set(true);
    a.why.set(CText::of(c"armed"));
    true
}
