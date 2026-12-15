//! The stop: X4's bytes back at the entry.
use super::c_api;
use super::state::{STATE, set_why};
use super::types::PATCHED;

/// X4's bytes back; the why says restore when the entry is no longer ours (cvc_restore).
pub fn restore() {
    STATE.handler.set(None);
    let head = c_api::head();
    let original: [u8; PATCHED] = [head[0], head[1], head[2], head[3], head[4]];
    if STATE.installed.get() != 0 && c_api::swap_entry_bytes(&STATE.patched.get(), &original) {
        STATE.installed.set(0);
        set_why(c"off");
    } else if STATE.installed.get() != 0 {
        set_why(c"restore");
    }
}
