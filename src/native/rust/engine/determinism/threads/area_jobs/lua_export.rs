//! The Lua methods gate.area_jobs, area_jobs_defer, area_jobs_slow, area_jobs_row and area_jobs_status (C's
//! lua/area_jobs_lua.h).
use x4::lua::Lua;

use super::state::STATE;
use super::{c_api, rows_write, sites_arm, status_write};

/// Bytes of the row and status buffers (C's char out[512]).
const OUT_BYTES: usize = 512;
/// The longest test slowdown in milliseconds (C's ms <= 20000).
const SLOW_MAX_MS: f64 = 20000.0;

/// gate.area_jobs(1), once the pilot modules are armed (C's lua_area_jobs).
pub fn area_jobs(lua: &mut Lua) -> i32 {
    let on = lua.number(1) == 1.0 && c_api::accept_ui() != 0 && sites_arm::sites_arm();
    lua.push_flag(on);
    1
}

/// gate.area_jobs_defer(on): native_gate_area_jobs_defer, a session default; 1 when set (C's lua_area_jobs_defer).
pub fn area_jobs_defer(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let set = c_api::accept_ui() != 0 && sites_arm::defer_set(on != 0.0);
    lua.push_flag(set);
    1
}

/// gate.area_jobs_slow(ms), test only: every deferred area job of this client first sleeps ms on its job thread
/// (C's lua_area_jobs_slow).
pub fn area_jobs_slow(lua: &mut Lua) -> i32 {
    let ms = lua.number(1);
    let ok = c_api::accept_ui() != 0
        && ms.is_finite()
        && (0.0..=SLOW_MAX_MS).contains(&ms)
        && x4::float::floor(ms) == ms;
    if ok {
        STATE.slow_ms.set(x4::float::to_u32_c(ms));
    }
    lua.push_flag(ok);
    1
}

/// gate.area_jobs_row(): the next AREA_JOB_ROW, or nil (C's lua_area_jobs_row).
pub fn area_jobs_row(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT_BYTES];
    let n = if c_api::accept_ui() != 0 { rows_write::row_next(&mut out) } else { 0 };
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.area_jobs_status(): the AREA_JOBS row (C's lua_area_jobs_status).
pub fn area_jobs_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; OUT_BYTES];
    let n = {
        let mut row = x4::Row::begin(&mut out);
        status_write::status_write(&mut row)
    };
    lua.push_text(&out[..n.max(0) as usize]);
    1
}
