//! Lua: gate.anim_listeners(1|2), gate.anim_listeners_status(), gate.anim_listeners_row(i), gate.anim_watch(...),
//! gate.anim_watch_row(i) (the probe, UI thread).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;
use x4::math::isfinite;

use super::c_api;
use super::served_write;
use super::state::STATE;
use super::status_write::status;
use super::types::WATCH_MAX;
use super::watch_write;

/// The largest runtime ID a watch argument may name (C's 2199023255551.0).
const WATCH_ID_MAX: f64 = 2_199_023_255_551.0;
/// The first double above the exact integers (C's 9007199254740992.0).
const EXACT_INTEGERS_END: f64 = 9_007_199_254_740_992.0;

/// gate.anim_listeners(1: scopes and cache builds | 2: the scopes only): 1 armed (C: lua_anim_listeners).
pub fn anim_listeners(lua: &mut Lua) -> i32 {
    let mode = lua.number(1);
    lua.push_flag((mode == 1.0 || mode == 2.0) && c_api::accept_ui() && c_api::arm(i32::from(mode == 1.0)));
    1
}

/// gate.anim_listeners_status(): the ANIM_LISTENERS row; an empty text when srow_done answers 0 or less
/// (C: lua_anim_listeners_status).
pub fn anim_listeners_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    let answer = {
        let mut row = Row::begin(&mut out);
        status(&mut row);
        row.length()
    };
    let n = c_api::status_done(&mut out, answer);
    lua.push_text(&out[..usize::try_from(n).unwrap_or(0)]);
    1
}

/// gate.anim_watch(id, ...): the watched objects (up to eight valid IDs); their count (C: lua_anim_watch).
pub fn anim_watch(lua: &mut Lua) -> i32 {
    let mut watch = STATE.watch.get();
    let mut n = 0;
    for index in 1..=WATCH_MAX as i32 {
        let value = lua.number(index);
        if isfinite(value) && (1.0..=WATCH_ID_MAX).contains(&value) && floor(value) == value {
            watch[n] = to_u64_c(value);
            n += 1;
        }
    }
    STATE.watch.set(watch);
    STATE.watch_count.set(if c_api::accept_ui() { n as u32 } else { 0 });
    lua.push_number(f64::from(STATE.watch_count.get()));
    1
}

/// gate.anim_watch_row(i): one ANIM_SET_ROW, nil when not there (C: lua_anim_watch_row).
pub fn anim_watch_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 256];
    let n = if !isfinite(index) || index < 0.0 {
        0
    } else {
        let mut row = Row::begin(&mut out);
        watch_write::row_text(to_u64_c(index), &mut row)
    };
    if n == 0 {
        lua.push_nil();
    } else {
        lua.push_text(&out[..n as usize]);
    }
    1
}

/// gate.anim_listeners_row(i): one ANIM_SERVED_ROW, nil when not there (C: lua_anim_listeners_row).
pub fn anim_listeners_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 512];
    let mut n = 0;
    if c_api::accept_ui()
        && isfinite(index)
        && (0.0..EXACT_INTEGERS_END).contains(&index)
        && floor(index) == index
    {
        let mut row = Row::begin(&mut out);
        n = served_write::row_text(to_u64_c(index), &mut row);
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
