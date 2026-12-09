//! The Lua methods: gate.gravidar_digest([rows]), gravidar_digest_frame(), gravidar_digest_row(index).
use x4::lua::Lua;
use x4::{Row, float, math};

use super::state::STATE;
use super::{c_api, digest_arm, frame_compute, rows_write, status_write};

/// Highest row index a Lua number can name exactly (2^53).
const INDEX_LIMIT: f64 = 9_007_199_254_740_992.0;

/// gate.gravidar_digest([rows]): arm the digest; rows is none or 0 for the digests only.
pub fn gravidar_digest(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(u8::from(digest_arm::arm(lua.number(1)))));
    1
}

/// gate.gravidar_digest_frame(): take the tick's digest and answer the status row; nil when not armed.
pub fn gravidar_digest_frame(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    let mut length = 0;
    if c_api::accept_ui() != 0 && STATE.armed.is_set() {
        frame_compute::frame_compute();
        length = status_write::status(&mut Row::begin(&mut out));
    }
    if length != 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.gravidar_digest_row(index): a row; nil past the end.
pub fn gravidar_digest_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 384];
    let mut length = 0;
    if c_api::accept_ui() != 0
        && math::isfinite(index)
        && (0.0..INDEX_LIMIT).contains(&index)
        && float::floor(index) == index
    {
        length = rows_write::row(&mut Row::begin(&mut out), float::to_u64_c(index));
    }
    if length != 0 {
        lua.push_text(&out[..length as usize]);
    } else {
        lua.push_nil();
    }
    1
}
