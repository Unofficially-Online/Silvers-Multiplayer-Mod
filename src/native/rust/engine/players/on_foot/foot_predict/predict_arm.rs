//! Arming and the stop (C's foot_predict/arming.h, first part).
use x4::CText;

use super::c_api;
use super::state::{ARMED, STATE};
use super::types::{FEATURES, Fit, MOUSE, Mode, PILOT_SLOTS, Slot};

/// The speed model's priors: ln of X4's own walk speeds 4, 4, 2 m/s, run x 2, slow x 0.5, crouch x 0.5, both x 1.
const PRIOR: [f64; FEATURES] =
    [1.3862943611, 1.3862943611, 0.6931471806, 0.6931471806, -0.6931471806, -0.6931471806, 0.0];
/// The priors' spread.
const SPREAD: [f64; FEATURES] = [0.25, 0.25, 0.25, 0.1, 0.1, 0.1, 0.1];

/// The mode a Lua text names (`present`, `observe`; anything else off); `text` is C's 7 bytes when C's length is 7.
pub fn mode_of(text: Option<&[u8]>) -> Mode {
    match text {
        Some(b"present") => Mode::PRESENT,
        Some(b"observe") => Mode::OBSERVE,
        _ => Mode::OFF,
    }
}

/// A slot as arming starts it: X4's rules (mouse gain, walk speeds), ready from the start.
pub fn slot_init(p: &mut Slot) {
    *p = Slot::ZERO;
    p.lag = 1;
    p.epoch = 1;
    p.ready_p = 1;
    p.ready_a = 1;
    p.gain[0] = MOUSE;
    p.gain[1] = -MOUSE;
    for i in 0..FEATURES {
        p.theta[i] = PRIOR[i];
        p.covariance[i * FEATURES + i] = SPREAD[i];
    }
}

/// gate.foot_predict(mode): before the start (with stage 2 armed); afterwards the same mode only.
pub fn arm(mode: Mode, started: bool) -> bool {
    if mode != Mode::PRESENT && mode != Mode::OBSERVE {
        return false;
    }
    if started {
        return ARMED.is_set() && STATE.mode.get() == mode;
    }
    if c_api::camera_mode() == 0 {
        STATE.stage.set(CText::of(c"refused"));
        return false;
    }
    STATE.mode.set(mode);
    ARMED.set(true);
    STATE.stage.set(CText::of(c"armed"));
    STATE.rows_on.set(false);
    STATE.slots.with_mut(|slots| {
        for p in slots.iter_mut().take(PILOT_SLOTS + 1) {
            slot_init(p);
        }
    });
    for counter in [
        &STATE.samples,
        &STATE.steps,
        &STATE.predictions,
        &STATE.short,
        &STATE.frames,
        &STATE.drawn,
        &STATE.snaps,
        &STATE.norecord,
        &STATE.lag_switches,
        &STATE.bank_starts,
        &STATE.checked,
        &STATE.corr_n,
        &STATE.last_tick,
        &STATE.row_seq,
        &STATE.eased,
    ] {
        counter.set(0);
    }
    STATE.resets.fill(0);
    STATE.guards.fill(0);
    STATE.walls_met.set(0);
    for sum in [
        &STATE.corr_m_sum,
        &STATE.corr_m_max,
        &STATE.corr_rad_sum,
        &STATE.corr_rad_max,
        &STATE.err_m_sum,
        &STATE.err_m_max,
        &STATE.err_rad_sum,
        &STATE.err_rad_max,
    ] {
        sum.set(0.0);
    }
    STATE.frame_valid.set(false);
    STATE.last_valid.set(false);
    STATE.lat_open.set(false);
    STATE.lat_timeouts.set(0);
    STATE.raw_ok.set(false);
    STATE.raw_tick.set(0);
    STATE.raw_fit.fill(Fit::ZERO);
    c_api::walk_unshift();
    STATE.live_now.set(false);
    STATE.step_cp_m.set(0.0);
    STATE.step_cr_rad.set(0.0);
    STATE.step_n.set(0);
    STATE.live_frames.set(0);
    STATE.raw.fill(0);
    STATE.sens.fill(0.0);
    STATE.raw_yes.fill(0.0);
    STATE.raw_against.fill(0.0);
    STATE.raw_none.fill(0.0);
    STATE.lat_n.fill(0);
    STATE.lat_ms.fill(0.0);
    STATE.lat_ticks.fill(0.0);
    true
}

/// gate.foot_predict_rows(): a FOOT_PREDICT_ROW per step, after gate.foot_predict.
pub fn rows_arm(started: bool) -> i32 {
    if !ARMED.is_set() {
        return 0;
    }
    if started {
        return STATE.rows_on.raw();
    }
    STATE.rows_on.set(true);
    1
}

/// The session's stop: nothing is drawn any more (stage 2 puts its bank back).
pub fn restore() {
    c_api::walk_restore();
    STATE.frame_valid.set(false);
    if ARMED.is_set() && STATE.stage.get().bytes().expect("fpred_stage") != b"failed" {
        STATE.stage.set(CText::of(c"stopped"));
    }
}
