//! The Lua methods gate.pose_local(mode, k) (mode 1 count, 2 on, 0 off; k: refresh every k visits, default 4; true
//! when it stands so) and gate.pose_local_status() (the POSE_LOCAL row; its counts since the last row).
use x4::Row;
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::c_api::arm;
use super::status_write;

/// Bytes of the status row.
const STATUS_BYTES: usize = 256;

/// gate.pose_local(mode, k).
pub fn pose_local(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    let k = lua.number(2);
    let ok = (0.0..=2.0).contains(&mode)
        && (0.0..=255.0).contains(&k)
        && f64::from(to_i32_c(mode)) == mode
        && f64::from(to_i32_c(k)) == k
        && arm(to_i32_c(mode) as u32 | (to_i32_c(k) as u32) << 8);
    lua.push_flag(ok);
    1
}

/// gate.pose_local_status().
pub fn pose_local_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let mut row = Row::begin(&mut out);
    status_write::status(&mut row);
    let n = row.finish().min(STATUS_BYTES - 1);
    lua.push_text(&out[..n]);
    1
}
