//! The tick check (ul_owned, ul_check): every patched target still jumps to our stub and our code is the one we
//! wrote; else stop 170 (stage site_changed).
use x4::Ordering;

use super::c_api;
use super::state::{STATE, bump, set_stage};
use super::types::TARGETS;

/// 1 while every patched target and its code are ours (ul_owned; the gate asks it too).
pub fn is_owned() -> bool {
    for i in 0..TARGETS as u32 {
        if (STATE.done.get() >> i) & 1 != 0 && (c_api::target_state(i) != 1 || !c_api::code_ok(i)) {
            return false;
        }
    }
    true
}

/// The gate tick's check: false stops with 170 (a failure counted once, then every tick false).
pub fn verify_owned() -> bool {
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if !is_owned() {
        set_stage(c"site_changed");
        bump(&STATE.failures);
        return false;
    }
    true
}
