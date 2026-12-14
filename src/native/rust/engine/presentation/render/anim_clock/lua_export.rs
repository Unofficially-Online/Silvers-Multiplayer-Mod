//! Lua: gate.anim_clock([rule]), gate.anim_clock_present(1|0), gate.anim_clock_rest(1|0), gate.anim_clock_status(),
//! gate.anim_clock_hold_row(i), gate.anim_clock_def_row(i) (the probe, UI thread).
use x4::Row;
use x4::float::{floor, to_u64_c};
use x4::lua::Lua;
use x4::math::isfinite;

use super::c_api;
use super::state::STATE;
use super::status_write::{definition_row_text, hold_row_text, status};
use super::types::DEFINITIONS;

/// The first double above the exact integers (C's 9007199254740992.0).
const EXACT_INTEGERS_END: f64 = 9_007_199_254_740_992.0;

/// The rule a name asks for: nil 'any', else 'ends', 'any', 'next', 'events'; -1 none.
fn rule_of(name: Option<&[u8]>) -> i32 {
    match name {
        None | Some(b"any") => 1,
        Some(b"ends") => 0,
        Some(b"next") => 2,
        Some(b"events") => 3,
        Some(_) => -1,
    }
}

/// gate.anim_clock([rule]): before the snapshot load; 1 armed (C: lua_anim_clock).
pub fn anim_clock(lua: &mut Lua) -> i32 {
    let which = rule_of(lua.text(1));
    lua.push_flag(c_api::accept_ui() && which >= 0 && c_api::arm(which));
    1
}

/// gate.anim_clock_present(1|0): the render pass inside a presentation scope counts as drawn; 1 when set
/// (C: lua_anim_clock_present).
pub fn anim_clock_present(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let ok = c_api::accept_ui() && (on == 0.0 || on == 1.0);
    if ok {
        STATE.present_render.set(i32::from(on == 1.0));
    }
    lua.push_flag(ok);
    1
}

/// gate.anim_clock_rest(1|0): a sequence at rest is answered at once; 1 when set (C: lua_anim_clock_rest).
pub fn anim_clock_rest(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let ok = c_api::accept_ui() && STATE.installed.get() != 0 && (on == 0.0 || on == 1.0);
    if ok {
        STATE.rest.set(i32::from(on == 1.0));
    }
    lua.push_flag(ok);
    1
}

/// gate.anim_clock_status(): the ANIM_CLOCK row (tick log) and ANIM_CLOCK_STOP (C: lua_anim_clock_status).
pub fn anim_clock_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    let answer = if c_api::accept_ui() {
        let mut row = Row::begin(&mut out);
        status(&mut row);
        row.end()
    } else {
        0
    };
    let n = c_api::status_done(&mut out, answer);
    lua.push_text(&out[..usize::try_from(n).unwrap_or(0)]);
    1
}

/// An index argument: a whole number in [0, end).
fn index_below(value: f64, end: f64) -> bool {
    isfinite(value) && value >= 0.0 && value < end && floor(value) == value
}

/// gate.anim_clock_hold_row(i): held sample i (ANIM_CLOCK_HOLD_ROW), nil past the last
/// (C: lua_anim_clock_hold_row).
pub fn anim_clock_hold_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 384];
    let mut n = 0;
    if c_api::accept_ui() && index_below(index, EXACT_INTEGERS_END) {
        let mut row = Row::begin(&mut out);
        n = hold_row_text(to_u64_c(index), &mut row);
    }
    push_row(lua, &out, n);
    1
}

/// gate.anim_clock_def_row(i): kept definition i (ANIM_CLOCK_DEF_ROW), nil past the last
/// (C: lua_anim_clock_def_row).
pub fn anim_clock_def_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 256];
    let mut n = 0;
    if c_api::accept_ui() && index_below(index, DEFINITIONS as f64) {
        let mut row = Row::begin(&mut out);
        n = definition_row_text(to_u64_c(index) as u32, &mut row);
    }
    push_row(lua, &out, n);
    1
}

/// The row's text, or nil when it is not there.
fn push_row(lua: &mut Lua, out: &[u8], n: i32) {
    if n > 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
}
