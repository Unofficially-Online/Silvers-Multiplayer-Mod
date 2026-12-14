//! Gate method for the protection status at stop.
use ::x4::Row;
use ::x4::lua::Lua;

use super::{c_api, status_write};

/// Return the complete row or nil when the UI is unavailable or the row did not fit.
pub fn status(lua: &mut Lua) -> i32 {
    let mut out = [0; 768];
    let mut n = 0;
    if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status_write::status(&mut row);
        n = row.end();
    }
    if n == 0 {
        lua.push_nil();
    } else {
        lua.push_text(&out[..n as usize]);
    }
    1
}
