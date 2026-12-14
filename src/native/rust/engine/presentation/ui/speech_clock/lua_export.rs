//! Lua: gate.speech_clock() at arming, gate.speech_clock_status() the SPEECH_CLOCK row.
use x4::lua::Lua;

use super::{c_api, clock_arm, status_write};

/// gate.speech_clock(): 1 armed, 0 refused.
pub fn speech_clock(lua: &mut Lua) -> i32 {
    lua.push_flag(clock_arm::arm());
    1
}

/// gate.speech_clock_status(): the SPEECH_CLOCK row, nil when refused or cut.
pub fn speech_clock_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    lua.push_status_row(c"speech_clock_status", &mut out, |row| {
        if c_api::accept_ui() {
            status_write::status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
