//! The Lua method gate.status_rows_status() (diagnostics/lua/status_row_lua.h).
use x4::Row;
use x4::lua::Lua;

use super::status_write;

/// gate.status_rows_status(): the cut counts' row, nil when it does not fit (lua_status_rows_status).
pub fn status_rows_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1536];
    let mut row = Row::begin(&mut out);
    status_write::status(&mut row);
    let n = row.end();
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
