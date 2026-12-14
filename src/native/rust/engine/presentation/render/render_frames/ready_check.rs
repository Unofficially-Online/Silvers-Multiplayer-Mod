//! Everything a render-only frame relies on; `missing` names the first gap (C's rf_ready).
use x4::{CText, Ordering};

use super::c_api;
use super::failure_note::pins;
use super::state::STATE;

/// The first precondition that does not hold, in C's order; None when all do.
fn first_missing() -> Option<&'static core::ffi::CStr> {
    if STATE.fps.get() == 0 {
        Some(c"off")
    } else if c_api::session_active() == 0 {
        Some(c"inactive")
    } else if c_api::boot_mode() == 0 || c_api::boot_phase() != 3 {
        Some(c"boot")
    } else if c_api::dt_installed() == 0 {
        Some(c"dt_word")
    } else if c_api::window_k() == 0 && c_api::protocol5_on() == 0 {
        Some(c"lookahead")
    } else if c_api::portable_wire() != 0 || c_api::portable_native() != 0 {
        Some(c"transport")
    } else if c_api::path_installed() == 0 || c_api::path_options() & 1 == 0 {
        Some(c"serial_pathing")
    } else if c_api::radar_installed() == 0 {
        Some(c"radar_serial")
    } else if c_api::render_rng_split_armed() == 0 {
        Some(c"render_rng_split")
    } else if c_api::passes_synced() == 0 {
        Some(c"pass_sync")
    } else if c_api::issued_tick() == 0 {
        Some(c"first_step")
    } else if !pins() {
        Some(c"pins")
    } else {
        None
    }
}

/// Notes the first gap (or "-") and the flag slot 10 reads; true when ready.
pub fn ready() -> bool {
    let missing = first_missing();
    STATE.missing.set(CText::of(missing.unwrap_or(c"-")));
    STATE.ready_flag.swap(i32::from(missing.is_none()), Ordering::SeqCst);
    missing.is_none()
}
