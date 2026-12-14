//! Display-only Lua methods, leaving the other render modules on their own bindings.
use x4::lua::Lua;
use x4::{CText, float};

use super::{c_api as c, clock_compute, control_arm, status_write, wide_sample, wide_write};

/// Decode the entire first argument before checking whether the session has started.
fn arm(lua: &mut Lua, camera: bool) -> i32 {
    let mode = control_arm::mode(lua.text(1).unwrap_or_default());
    lua.push_flag(control_arm::arm(camera, mode, c::used() != 0));
    1
}

/// Select the camera offset before boot or confirm its current setting.
pub fn camera(lua: &mut Lua) -> i32 {
    arm(lua, true)
}

/// Select the world offset independently of the camera.
pub fn motion(lua: &mut Lua) -> i32 {
    arm(lua, false)
}

/// Enable the display trace only after arming and before the first start.
pub fn rows(lua: &mut Lua) -> i32 {
    let ok = c::armed.get() != 0 && (c::used() == 0 || c::rows_on.get() != 0);
    if ok {
        c::rows_on.set(1);
    }
    lua.push_flag(ok);
    1
}

/// Return a single status string or nil after the UI and row checks.
fn status(lua: &mut Lua, name: CText, out: &mut [u8], write: impl FnOnce(&mut x4::Row<'_>)) -> i32 {
    let n = c::status_done(name, out, write);
    if n == 0 {
        lua.push_nil();
    } else {
        lua.push_text(&out[..n]);
    }
    1
}

/// Give the probe the display counters with its original buffer limit.
pub fn display_status(lua: &mut Lua) -> i32 {
    status(lua, CText::of(c"render_display_status"), &mut [0; 2048], status_write::status)
}

/// Preserve the conversion of an integral Lua cursor, including values outside the unsigned range.
pub fn display_row(lua: &mut Lua) -> i32 {
    let mut out = [0; 256];
    let cursor = lua.number(1);
    let mut next = 0;
    let n = if c::accept_ui() != 0 && cursor.is_finite() && cursor >= 0.0 && float::floor(cursor) == cursor {
        c::detail(float::to_u64_c(cursor), out.as_mut_ptr().cast(), out.len(), &mut next)
    } else {
        0
    };
    if n == 0 {
        lua.push_nil();
        return 1;
    }
    lua.push_text(&out[..n as usize]);
    lua.push_number(next as f64);
    2
}

/// Select a named presentation clock.
pub fn clock(lua: &mut Lua) -> i32 {
    let mode = clock_compute::mode(lua.text(1).unwrap_or_default());
    lua.push_flag(clock_compute::arm(mode, c::used() != 0));
    1
}

/// Only the exact numeric values zero and one are accepted.
pub fn wide(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let ok = (on == 0.0 || on == 1.0) && wide_sample::arm(i32::from(on == 1.0), c::used() != 0);
    lua.push_flag(ok);
    1
}

/// Return the wide sampling counters or nil.
pub fn wide_status(lua: &mut Lua) -> i32 {
    status(lua, CText::of(c"render_wide_status"), &mut [0; 512], wide_write::status)
}
