//! The six script methods, including separate buffers for entries and audit rows.
use ::x4::Row;
use ::x4::c::slice_mut;
use ::x4::float::{floor, to_i32_c, to_u32_c};
use ::x4::lua::Lua;

use super::{audit, c_api, status_write};

/// Complete the status row even for a rejected UI call.
pub fn status(lua: &mut Lua) -> i32 {
    lua.push_status_row(c"unwind_status", &mut [0; 512], |row| {
        if c_api::accept_ui() != 0 {
            status_write::status(row);
        }
        row.end()
    });
    1
}

/// Read the argument before checking acceptance and use the caller's original numeric conversion.
fn indexed(lua: &mut Lua, audit: bool, write: fn(u32, &mut Row<'_>)) -> i32 {
    let index = lua.number(1);
    if c_api::accept_ui() != 0 && index.is_finite() && index >= 0.0 && floor(index) == index {
        let out = slice_mut(c_api::row_buffer(i32::from(audit)), 1024);
        let mut row = Row::begin(out);
        write(to_u32_c(index), &mut row);
        let n = row.end();
        if n != 0 {
            lua.push_text(&out[..n as usize]);
            return 1;
        }
    }
    lua.push_nil();
    1
}

/// Return the indexed entry, or nil.
pub fn entry(lua: &mut Lua) -> i32 {
    indexed(lua, false, status_write::entry)
}

/// Enable comparisons until reset.
pub fn compare(lua: &mut Lua) -> i32 {
    let ok = c_api::accept_ui() != 0;
    if ok {
        c_api::enable_compare();
    }
    lua.push_flag(ok);
    1
}

/// Accept only off, sampled verification and full verification.
pub fn fast(lua: &mut Lua) -> i32 {
    let value = lua.number(1);
    let ok = c_api::accept_ui() != 0 && matches!(value, 0.0 | 1.0 | 2.0);
    if ok {
        c_api::set_mode(to_i32_c(value));
    }
    lua.push_flag(ok);
    1
}

/// Return the number of recorded regions, or zero while UI calls are refused.
pub fn scan(lua: &mut Lua) -> i32 {
    let count = if c_api::accept_ui() != 0 { audit::scan() } else { 0 };
    lua.push_number(f64::from(count));
    1
}

/// Return an indexed audit row, or nil.
pub fn audit_row(lua: &mut Lua) -> i32 {
    indexed(lua, true, audit::row)
}
