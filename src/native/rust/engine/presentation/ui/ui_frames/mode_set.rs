//! The mode and the stage: gate.ui_frames before the start, the step note, the stop, a failure.
use x4::CText;

use super::c_api;
use super::state::STATE;
use super::types::{MODE_OBSERVE, MODE_OFF, MODE_ON};

/// Marks the module failed; the first reason is kept (uif_fail; C's strcmp faults on a NULL reason, so does this).
pub fn fail(why: CText) {
    if why_is_none() {
        STATE.why.set(why);
    }
    STATE.stage.set(CText::of(c"failed"));
}

/// Whether no failure reason is set yet (C's `!strcmp(uif_why, "-")`; a NULL reason faults as C's strcmp).
pub fn why_is_none() -> bool {
    STATE.why.get().bytes().expect("uif_why") == b"-"
}

/// gate.ui_frames(mode): before the start any mode (on needs the render-only frames); afterwards the same only.
pub fn configure(mode: i32, started: bool) -> bool {
    if mode != MODE_OFF && mode != MODE_ON && mode != MODE_OBSERVE {
        return false;
    }
    if started {
        return STATE.mode.get() == mode;
    }
    if mode != 0 && c_api::render_fps() == 0 {
        return false;
    }
    STATE.mode.set(mode);
    STATE.stage.set(if mode == MODE_ON {
        CText::of(c"armed")
    } else if mode == MODE_OBSERVE {
        CText::of(c"observe")
    } else {
        CText::of(c"off")
    });
    STATE.why.set(CText::of(c"-"));
    STATE.map_off.set(0);
    STATE.pins_checked.set(0);
    true
}

/// path_release's end (every admitted step): the step's own map update starts now (uif_step_note).
pub fn step_note() {
    if STATE.mode.get() != 0 {
        STATE.step_at.set(c_api::qpc());
    }
}

/// The session's end: a running stage becomes "stopped", a failed one stays (uif_restore).
pub fn restore() {
    if STATE.mode.get() != 0 && STATE.stage.get().bytes().expect("uif_stage") != b"failed" {
        STATE.stage.set(CText::of(c"stopped"));
    }
}
