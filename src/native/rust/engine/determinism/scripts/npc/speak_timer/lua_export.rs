//! gate.speak_timer() and gate.speak_timer_status().
use x4::gate;
use x4::lua::Lua;

use super::sites_arm::arm;
use super::status_write::status_write;

/// gate.speak_timer(): arm before the first step (1 or 0).
pub fn speak_timer(lua: &mut Lua) -> i32 {
    lua.push_flag(arm());
    1
}

/// gate.speak_timer_status(): the SPEAK_TIMER row, or nil.
pub fn speak_timer_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    lua.push_status_row(c"speak_timer_status", &mut out, |row| {
        if gate::accept_frame_thread() {
            status_write(row);
            row.end()
        } else {
            0
        }
    });
    1
}
