//! The Lua method gate.field_scan_status (C's field_scan/field_scan_lua.h).
use x4::CText;
use x4::lua::Lua;

use super::{c_api, status_write};

/// Bytes of the status buffer (C's char out[1536]).
const STATUS_BYTES: usize = 1536;

/// gate.field_scan_status(): its row, nil when there is none (C's lua_field_scan_status).
pub fn field_scan_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if c_api::accept_ui() != 0 {
        let mut row = x4::Row::begin(&mut out);
        status_write::status_write(&mut row)
    } else {
        0
    };
    let n = c_api::status_done(CText::of(c"field_scan_status"), &mut out, answer);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
