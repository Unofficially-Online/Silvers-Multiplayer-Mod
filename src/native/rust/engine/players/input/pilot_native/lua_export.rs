//! The Lua methods gate.pilot_native(requests) and gate.pilot_native_refusals() (UI thread).
use x4::c::is;
use x4::lua::Lua;

use super::c_api;

/// gate.pilot_native_refusals' buffer (`char out[2048]`).
const REFUSALS_BYTES: usize = 2048;

/// gate.pilot_native(requests): X4's own controls for this client's 'native' capture; 1 armed (lua_pilot_native).
pub fn pilot_native(lua: &mut Lua) -> i32 {
    let requests = lua.number(1);
    // C's `(int)requests` after the 0-or-1 test: exactly 0 or 1.
    let ok = (requests == 0.0 || requests == 1.0) && is(c_api::arm(i32::from(requests == 1.0)));
    lua.push_flag(ok);
    1
}

/// gate.pilot_native_refusals(): the refused flight actions since the last call, nil when none
/// (lua_pilot_native_refusals).
pub fn pilot_native_refusals(lua: &mut Lua) -> i32 {
    let mut out = [0u8; REFUSALS_BYTES];
    let n = if is(c_api::accept_ui()) && is(c_api::armed()) { c_api::refusals_text(&mut out) } else { 0 };
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
