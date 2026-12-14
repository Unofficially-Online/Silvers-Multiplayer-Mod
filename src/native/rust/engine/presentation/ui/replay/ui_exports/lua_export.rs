//! The gate.ui_exports_* functions (tools/dev/native_gate_probe.lua and the FFI relay, the UI thread): arming,
//! the marks, the captured calls, the hooked exports' names and entries, the rows and the relay's bracket.
use x4::lua::Lua;
use x4::state::CText;
use x4::{Ordering, Row, float, math};

use super::c_api;
use super::captures_read::read_capture;
use super::exports_arm::arm;
use super::marks_set::{set_block, set_relay};
use super::state::STATE;
use super::status_write::{write_row, write_status};
use super::types::{MODE_BLOCK, MODE_OBSERVE, MODE_OFF, RECORD};

/// gate.ui_exports_take's buffer (C's `char out[2 * UX_RECORD + 1]`).
const TAKE_BYTES: usize = 2 * RECORD + 1;
/// gate.ui_exports_status's buffer (C's `char out[1536]`).
const STATUS_BYTES: usize = 1536;
/// gate.ui_exports_row's buffer (C's `char out[256]`).
const ROW_BYTES: usize = 256;

/// The first `n` bytes of `out`, or nil when there are none.
fn push_text_or_nil(lua: &mut Lua, out: &[u8], n: i32) -> i32 {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// A hooked export's index from a Lua number: finite, whole, from 0 below the hooked count.
fn hooked_index(value: f64) -> Option<usize> {
    let ok = math::isfinite(value)
        && value >= 0.0
        && value < f64::from(STATE.count.get())
        && math::floor(value) == value;
    ok.then(|| float::to_u32_c(value) as usize)
}

/// gate.ui_exports(mode): 'observe' or 'block', before the snapshot load; 1 armed.
pub fn ui_exports(lua: &mut Lua) -> i32 {
    let mode = match lua.text(1) {
        Some(b"observe") => MODE_OBSERVE,
        Some(b"block") => MODE_BLOCK,
        _ => MODE_OFF,
    };
    lua.push_flag(mode != MODE_OFF && arm(mode));
    1
}

/// gate.ui_exports_relay_kinds(name, kinds): relay a hooked export; 1 done.
pub fn ui_exports_relay_kinds(lua: &mut Lua) -> i32 {
    let name = lua.text(1);
    let kinds = lua.text(2);
    let done = match (name, kinds) {
        (Some(name), Some(kinds)) => STATE.installed.get() != 0 && set_relay(name, kinds),
        _ => false,
    };
    lua.push_flag(done);
    1
}

/// gate.ui_exports_take(): the oldest captured UI call as hex, or nil.
pub fn ui_exports_take(lua: &mut Lua) -> i32 {
    let mut out = [0u8; TAKE_BYTES];
    let n = if c_api::accept_ui() != 0 { read_capture(&mut out) } else { 0 };
    push_text_or_nil(lua, &out, n)
}

/// gate.ui_exports_name(i): hooked export i's name, or nil.
pub fn ui_exports_name(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    match hooked_index(index) {
        Some(i) => lua.push_text(STATE.name.at(i).bytes().expect("ux_name")),
        None => lua.push_nil(),
    }
    1
}

/// gate.ui_exports_address(i): hooked export i's original entry as a number, for the relay's replay (a function
/// pointer: X4 refuses some FFI symbols to extension code; the pointer passes no stub).
pub fn ui_exports_address(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    match hooked_index(index).filter(|_| STATE.installed.get() != 0) {
        Some(i) => lua.push_number(c_api::address_number(STATE.target.at(i))),
        None => lua.push_nil(),
    }
    1
}

/// gate.ui_exports_block(name): mark a hooked export for 'block'; 1 if hooked.
pub fn ui_exports_block(lua: &mut Lua) -> i32 {
    let marked = match lua.text(1) {
        Some(name) => STATE.installed.get() != 0 && set_block(name),
        None => false,
    };
    lua.push_flag(marked);
    1
}

/// gate.ui_exports_status(): the UI_EXPORTS row, nil when not accepted.
pub fn ui_exports_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    out[0] = 0;
    let answer = if c_api::accept_ui() != 0 { write_status(&mut Row::begin(&mut out)) } else { 0 };
    let n = c_api::status_done(CText::of(c"ui_exports_status"), &mut out, answer);
    push_text_or_nil(lua, &out, n)
}

/// gate.ui_exports_row(i): UI_EXPORT_ROW i, nil past the last.
pub fn ui_exports_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; ROW_BYTES];
    let mut n = 0;
    if c_api::accept_ui() != 0 && math::isfinite(index) && index >= 0.0 && math::floor(index) == index {
        n = write_row(float::to_u64_c(index), &mut Row::begin(&mut out));
    }
    push_text_or_nil(lua, &out, n)
}

/// gate.ui_exports_relay(1|0): brackets the probe's apply of relayed calls (calls inside are not UI writes);
/// the depth.
pub fn ui_exports_relay(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    if on == 1.0 {
        STATE.relay_depth.fetch_add(1, Ordering::SeqCst);
    } else if STATE.relay_depth.load(Ordering::SeqCst) > 0 {
        STATE.relay_depth.fetch_sub(1, Ordering::SeqCst);
    }
    lua.push_number(f64::from(STATE.relay_depth.load(Ordering::SeqCst)));
    1
}
