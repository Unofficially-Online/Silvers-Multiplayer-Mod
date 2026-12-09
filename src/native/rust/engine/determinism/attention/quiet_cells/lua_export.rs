//! The Lua method gate.quiet_cells_status (C's lua/quiet_cells_lua.h).
use x4::CText;
use x4::lua::Lua;

use super::{c_api, status_write};

/// Bytes of the status buffer (C's char out[1024]).
const STATUS_BYTES: usize = 1024;

/// gate.quiet_cells_status(): its row, nil when there is none (C's lua_quiet_cells_status).
pub fn quiet_cells_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if c_api::accept_ui() != 0 {
        let mut row = x4::Row::begin(&mut out);
        status_write::status_write(&mut row)
    } else {
        0
    };
    let n = c_api::status_done(CText::of(c"quiet_cells_status"), &mut out, answer);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
