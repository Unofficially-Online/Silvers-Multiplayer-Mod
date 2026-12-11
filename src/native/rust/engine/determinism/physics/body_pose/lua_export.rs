//! gate.body_pose, gate.body_pose_status and gate.body_pose_row (the probe calls them on the UI thread).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;

use super::c_api;
use super::sites_arm::arm;
use super::status_write::{row_text_write, rows_count, status_write};
use super::types::Mode;

/// The mode a Lua text names (C's strcmp, which stops at a NUL), OFF when none.
fn mode_named(text: Option<&[u8]>) -> Mode {
    let name = text.map(|bytes| bytes.split(|&byte| byte == 0).next().unwrap_or(bytes));
    match name {
        Some(b"sim") => Mode::SIM,
        Some(b"observe") => Mode::OBSERVE,
        _ => Mode::OFF,
    }
}

/// gate.body_pose(mode): 'sim' or 'observe' (native_gate_body_pose); 1 armed.
pub fn body_pose(lua: &mut Lua) -> i32 {
    let mode = mode_named(lua.text(1));
    lua.push_flag(mode != Mode::OFF && arm(mode));
    1
}

/// gate.body_pose_status(): the module's status row, or nil.
pub fn body_pose_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    lua.push_status_row(c"body_pose_status", &mut out, |row| {
        if c_api::accept_ui() { status_write(row) } else { 0 }
    });
    1
}

/// gate.body_pose_row(index): the BODY_POSE_ROW of that index, or nil.
pub fn body_pose_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 640];
    let mut n = 0;
    if c_api::accept_ui() && index.is_finite() && index >= 0.0 && floor(index) == index {
        let count = rows_count();
        let mut row = Row::begin(&mut out);
        n = row_text_write(to_u64_c(index), count, &mut row);
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
