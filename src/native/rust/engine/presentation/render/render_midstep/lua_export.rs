//! The Lua methods gate.render_midstep, gate.render_midstep_status, gate.render_present_status and render_display's
//! gate.render_pace_status, hosted here (UI thread; C's render_midstep_lua.h).
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::c_api;
use super::presents_note::configure;
use super::status_write::{present_status, status};
use super::types::{PACE_BYTES, PRESENT_BYTES, STATUS_BYTES};

/// gate.render_midstep(on): 1 when configured (before the start; afterwards when equal).
pub fn render_midstep(lua: &mut Lua) -> i32 {
    let on = to_i32_c(lua.number(1));
    lua.push_number(f64::from(i32::from(configure(on, c_api::started() != 0))));
    1
}

/// gate.render_midstep_status(): the RENDER_MIDSTEP row as srow_done keeps it, nil when none.
pub fn render_midstep_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"render_midstep_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        status(row);
        row.end()
    });
    1
}

/// gate.render_present_status(): the RENDER_PRESENT row as srow_done keeps it, nil when none.
pub fn render_present_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; PRESENT_BYTES];
    lua.push_status_row(c"render_present_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        present_status(row);
        row.end()
    });
    1
}

/// gate.render_pace_status(): render_display's RENDER_PACE row (its rpace_status) as srow_done keeps it.
pub fn render_pace_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; PACE_BYTES];
    lua.push_status_row(c"render_pace_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        let mut n = 0;
        row.write_part(|rest| {
            n = c_api::rpace_status(rest.as_mut_ptr().cast(), rest.len());
            n
        });
        n
    });
    1
}
