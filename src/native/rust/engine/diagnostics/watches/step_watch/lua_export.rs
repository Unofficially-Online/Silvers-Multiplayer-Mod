//! The Lua methods gate.step_watch(ms) and gate.step_watch_status() (step_watch_lua.h): process-wide like the
//! crash note, armed at load before gate.start names the UI thread, so neither asks accept_ui.
use x4::float::to_u32_c;
use x4::lua::Lua;
use x4::{Row, math};

use super::c_api;
use super::status_write;

/// gate.step_watch(ms): arm with a whole threshold of 500..600000 ms; 1 armed, else 0 (lua_step_watch).
pub fn step_watch(lua: &mut Lua) -> i32 {
    let ms = lua.number(1);
    let armed = math::isfinite(ms)
        && (500.0..=600_000.0).contains(&ms)
        && math::floor(ms) == ms
        && c_api::arm(to_u32_c(ms));
    lua.push_flag(armed);
    1
}

/// gate.step_watch_status(): the status row, nil when it does not fit (lua_step_watch_status).
pub fn step_watch_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 384];
    let mut row = Row::begin(&mut out);
    status_write::status(&mut row);
    let n = row.end();
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
