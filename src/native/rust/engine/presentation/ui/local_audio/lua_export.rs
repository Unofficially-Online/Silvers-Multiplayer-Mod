//! Lua: gate.local_audio(1), gate.local_audio_status() (the probe, frame thread).
use x4::lua::Lua;

use super::c_api;
use super::status_write::status;

/// gate.local_audio(1): 1 armed (C: lua_local_audio).
pub fn local_audio(lua: &mut Lua) -> i32 {
    let armed = lua.number(1) == 1.0 && c_api::accept_ui() && c_api::arm();
    lua.push_flag(armed);
    1
}

/// gate.local_audio_status(): the LOCAL_AUDIO row (C: lua_local_audio_status).
pub fn local_audio_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 320];
    lua.push_status_row(c"local_audio_status", &mut out, |row| {
        if c_api::accept_ui() {
            status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
