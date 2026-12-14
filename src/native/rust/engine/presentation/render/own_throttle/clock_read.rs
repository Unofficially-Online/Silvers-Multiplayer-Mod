//! The game time of the UI thread in the probe's frame, and the time one admitted tick advances.
use x4::data::thread_state;
use x4::tls;

use super::c_api;
use super::state::STATE;

/// The thread's game time (X4's per-thread block, read guarded), a test's override, 0 when none (othr_now).
pub fn now() -> f64 {
    let override_s = STATE.shown.now_override_s.get();
    if override_s != 0.0 {
        return override_s;
    }
    let slots = tls::slot_array();
    if slots.is_null() {
        return 0.0;
    }
    let block = x4::Address::new(slots.load_plain::<usize>());
    if block.is_null() {
        return 0.0;
    }
    match block.offset(thread_state::GAME_TIME).read::<f64>() {
        Some(now) if now.is_finite() => now,
        _ => 0.0,
    }
}

/// The game time one admitted tick advances: the measured one, else the session's tick (othr_tick_dt).
pub fn tick_dt() -> f64 {
    let dt = STATE.shown.dt_s.get();
    if dt > 0.0 { dt } else { c_api::predict_dt() }
}
