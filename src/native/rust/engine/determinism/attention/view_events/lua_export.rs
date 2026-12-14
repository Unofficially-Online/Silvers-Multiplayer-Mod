//! The Lua methods gate.view_events and gate.view_events_status (C's lua/view_events_lua.h).
use x4::CText;
use x4::lua::Lua;

use super::{c_api, module_arm, status_write};

/// Bytes of the status buffer (C's char out[192]).
const STATUS_BYTES: usize = 192;

/// gate.view_events(on): arm when on is 1 (C's lua_view_events).
pub fn view_events(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    lua.push_flag(c_api::accept_ui() != 0 && on == 1.0 && module_arm::module_arm());
    1
}

/// gate.view_events_status(): its row, nil when there is none (C's lua_view_events_status).
pub fn view_events_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if c_api::accept_ui() != 0 {
        let mut row = x4::Row::begin(&mut out);
        status_write::status_write(&mut row)
    } else {
        0
    };
    let n = c_api::status_done(CText::of(c"view_events_status"), &mut out, answer);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
