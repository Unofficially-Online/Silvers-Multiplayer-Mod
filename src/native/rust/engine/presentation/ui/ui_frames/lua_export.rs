//! The Lua methods gate.ui_frames(mode, notice, echo), gate.ui_frames_status(), gate.ui_frames_extra().
use x4::lua::Lua;

use super::c_api;
use super::mode_set::configure;
use super::state::STATE;
use super::status_write;
use super::types::MODE_ON;

/// gate.ui_frames(mode, notice, echo): at arming, 1 on, 2 'observe', 0 off (C's `(int)`: to_i32_c); 1 done.
/// Before the start, notice / echo 1 turn on the waiting HUD (presentation/ui/stall_ui.h) with mode on.
pub fn ui_frames(lua: &mut Lua) -> i32 {
    let mode = x4::float::to_i32_c(lua.number(1));
    let used = c_api::used() != 0;
    let done = configure(mode, used);
    if done && !used {
        let on = STATE.mode.get() == MODE_ON;
        let notice = i32::from(on && lua.number(2) == 1.0);
        let echo = i32::from(on && lua.number(3) == 1.0);
        c_api::stall_configure(notice, echo);
    }
    lua.push_flag(done);
    1
}

/// gate.ui_frames_status(): the UI_FRAMES row (it also starts a new status window); nil when the UI is not ready.
pub fn ui_frames_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1280];
    lua.push_status_row(c"ui_frames_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            status_write::status(row);
            row.end()
        } else {
            0
        }
    });
    1
}

/// gate.ui_frames_extra(): 1 inside an extra frame's UI pass (the probe's per-step frame waits for the step).
pub fn ui_frames_extra(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::extra_read() != 0);
    1
}
