//! Session switches and trace queries exposed to Lua.
use x4::lua::Lua;
use x4::{float, math};

use super::types::{OBSERVE, SYNC};
use super::{activation_track, assets_keep, c_api as c, hooks_arm};

/// Only the two exact mode strings arm playback. Arming checks its own worker.
pub fn play(lua: &mut Lua) -> i32 {
    let ok = match lua.text(1) {
        Some(b"observe") => hooks_arm::arm(OBSERVE),
        Some(b"sync") => hooks_arm::arm(SYNC),
        _ => false,
    };
    lua.push_flag(ok);
    1
}

/// Read the numeric toggle before checking the UI thread.
pub fn keep(lua: &mut Lua) -> i32 {
    let value = lua.number(1);
    lua.push_flag(c::accept_ui() != 0 && assets_keep::enable(value != 0.0));
    1
}

/// Choose the level for a moving body.
pub fn near(lua: &mut Lua) -> i32 {
    let level = lua.number(1);
    lua.push_flag(c::accept_ui() != 0 && activation_track::set_near(level));
    1
}

/// Choose the level for an activating NPC.
pub fn near_activation(lua: &mut Lua) -> i32 {
    let level = lua.number(1);
    lua.push_flag(c::accept_ui() != 0 && activation_track::set_activation(level));
    1
}

/// A refusal clears noload. The returned acceptance is a second check.
pub fn noload(lua: &mut Lua) -> i32 {
    let value = lua.number(1);
    c::noload.set(i32::from(c::accept_ui() != 0 && value != 0.0));
    lua.push_flag(c::accept_ui() != 0);
    1
}

/// A refusal leaves view filtering unchanged. Enabling loads disables the pass.
pub fn view_loads(lua: &mut Lua) -> i32 {
    let value = lua.number(1);
    if c::accept_ui() != 0 {
        c::view_pass.set(i32::from(value == 0.0));
    }
    lua.push_flag(c::accept_ui() != 0);
    1
}

/// Both queries return nil for a missing or truncated row.
fn answer(lua: &mut Lua, out: &[u8], n: usize) -> i32 {
    if n == 0 {
        lua.push_nil();
    } else {
        lua.push_text(&out[..n]);
    }
    1
}

/// Register the summary even on refusal.
pub fn status(lua: &mut Lua) -> i32 {
    let mut out = [0; 4096];
    let n = c::status_done(&mut out);
    answer(lua, &out, n)
}

/// Accept only exact nonnegative integer indices below the double precision limit.
pub fn row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0; 384];
    let n = if c::accept_ui() != 0
        && index.is_finite()
        && (0.0..9_007_199_254_740_992.0).contains(&index)
        && math::floor(index) == index
    {
        c::detail(float::to_u64_c(index), &mut out)
    } else {
        0
    };
    answer(lua, &out, n)
}
