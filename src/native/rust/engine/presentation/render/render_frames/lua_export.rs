//! The Lua methods gate.render_frames, gate.render_frames_status and gate.render_split (UI thread; C's
//! render_frames_lua.h).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::pacing_set::configure;
use super::status_write::{split, status};
use super::types::{SPLIT_BYTES, STATUS_BYTES};

/// gate.render_frames(fps): 1 when configured (before the start; afterwards when equal).
pub fn render_frames(lua: &mut Lua) -> i32 {
    let fps = lua.number(1);
    lua.push_flag(configure(fps, c_api::started() != 0));
    1
}

/// gate.render_frames_status(): the RENDER_FRAMES row as srow_done keeps it, nil when none.
pub fn render_frames_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(c"render_frames_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        status(row);
        row.end()
    });
    1
}

/// gate.render_split(): the last step's frame split, nil when refused.
pub fn render_split(lua: &mut Lua) -> i32 {
    let mut out = [0u8; SPLIT_BYTES];
    let n = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        split(&mut row);
        row.end()
    } else {
        0
    };
    if n > 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
