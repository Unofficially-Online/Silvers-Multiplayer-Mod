//! Physics trace controls and row readers in their original registration order.
use x4::float;
use x4::lua::Lua;

use super::types::{CHILD, CHILD_TICKS, ROW_TICKS};
use super::{c_api as c, install, rows};

/// Accept an exact integer in the supplied inclusive range.
fn whole(value: f64, min: u32, max: u32) -> Option<u32> {
    ((f64::from(min)..=f64::from(max)).contains(&value) && float::floor(value) == value)
        .then(|| float::to_u32_c(value))
}

/// A zero upper bound enables step rows alone.
pub fn arm(lua: &mut Lua) -> i32 {
    let ticks = whole(lua.number(1), 0, ROW_TICKS);
    lua.push_flag(ticks.is_some_and(install::arm));
    1
}

/// A missing or zero lower bound requests child rows starting at tick one.
pub fn children(lua: &mut Lua) -> i32 {
    let ticks = lua.number(1);
    let from = lua.number(2);
    let first = if from == 0.0 { 1.0 } else { from };
    let ok = whole(ticks, 1, CHILD_TICKS)
        .is_some_and(|n| whole(first, 1, n).is_some_and(|start| install::children(n, start)));
    lua.push_flag(ok);
    1
}

/// Set the first tick for detailed body and contact records.
pub fn from(lua: &mut Lua) -> i32 {
    let first = whole(lua.number(1), 1, ROW_TICKS);
    lua.push_flag(first.is_some_and(install::from_tick));
    1
}

/// Include bodies with a saved identity.
pub fn saved(lua: &mut Lua) -> i32 {
    lua.push_flag(install::saved());
    1
}

/// Return nil for an unavailable or truncated row.
fn result(lua: &mut Lua, out: &[u8], n: i32) -> i32 {
    if n > 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// Only status participates in the gate's status-row checker, including on UI refusal.
pub fn status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 2048];
    let ptr = out.as_mut_ptr().cast();
    let n = if c::accept_ui() != 0 { rows::status(ptr, out.len()) } else { 0 };
    let len = c::done(c"physics_trace_status".as_ptr(), ptr, out.len(), n);
    result(lua, &out, len)
}

/// The largest exact accepted index is 2^53 minus one. Only an exact one means final.
pub fn row(lua: &mut Lua) -> i32 {
    let kind = lua.number(1);
    let index = lua.number(2);
    let last = lua.number(3);
    let mut out = [0u8; 1024];
    let n = if c::accept_ui() != 0
        && let Some(kind) = whole(kind, 0, CHILD)
        && (0.0..9_007_199_254_740_992.0).contains(&index)
        && float::floor(index) == index
    {
        rows::read(kind, float::to_u64_c(index), last == 1.0, out.as_mut_ptr().cast(), out.len())
    } else {
        0
    };
    result(lua, &out, n)
}
