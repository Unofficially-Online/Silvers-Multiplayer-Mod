//! The UI's userdata exports, reached through our jumps: a menu's read sees the shadow first, a menu's write
//! stays in the shadow (udv_get_user_data, udv_get_user_data_signed, udv_set_user_data; UI thread).
use x4::{CText, Ordering};

use super::c_api;
use super::state::STATE;
use super::types::SIM_KEYS;

/// A read through GetUserData or GetUserDataSigned: the shadow's value while armed, else X4's own export's.
fn read(name: CText, original: fn(CText) -> CText) -> CText {
    STATE.counts.ui_reads.fetch_add(1, Ordering::SeqCst);
    let value = if STATE.armed.get() != 0 { c_api::shadow_get(name) } else { CText::NULL };
    if !value.is_null() {
        STATE.counts.shadow_hits.fetch_add(1, Ordering::SeqCst);
        return value;
    }
    original(name)
}

/// GetUserData through our jump (udv_get_user_data).
pub fn get(name: CText) -> CText {
    read(name, c_api::original_get)
}

/// GetUserDataSigned through our jump (udv_get_user_data_signed).
pub fn get_signed(name: CText) -> CText {
    read(name, c_api::original_get_signed)
}

/// SetUserData through our jump: into the shadow only while armed; X4's own answer to a bad call
/// (udv_set_user_data).
pub fn set(name: CText, value: CText) {
    if STATE.armed.get() == 0 || name.is_null() || value.is_null() {
        c_api::original_set(name, value);
        return;
    }
    STATE.counts.ui_writes.fetch_add(1, Ordering::SeqCst);
    for key in SIM_KEYS {
        if name.is(key) {
            STATE.counts.sim_writes.fetch_add(1, Ordering::SeqCst);
            // C: snprintf(udv_last_sim, 64, "%s", name), the name being this key
            let mut last = [0; super::types::LAST_SIM_BYTES];
            for (to, &from) in last.iter_mut().zip(key.to_bytes()) {
                *to = from as core::ffi::c_char;
            }
            STATE.last_sim.set(last);
        }
    }
    c_api::shadow_put(name, value);
}
