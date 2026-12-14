//! The gate.path_pass_status Lua method (UI thread; C: lua/path_pass_lua.h). The module is armed by
//! gate.path_parallel's fifth argument (path_parallel's Lua file).
use x4::lua::Lua;

use super::c_api;
use super::status_write::write_status;

/// The status method's buffer (C's `char out[1024]`).
const OUT: usize = 1024;

/// gate.path_pass_status(): the PATH_PASS row, or nil.
pub fn path_pass_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT];
    lua.push_status_row(c"path_pass_status", &mut out, |row| {
        if c_api::accept_ui() != 0 {
            write_status(row);
            row.end()
        } else {
            0
        }
    });
    1
}
