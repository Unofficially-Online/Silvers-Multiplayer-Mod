//! The Lua surface (the probe, UI thread): gate.tick_dynamic(min, max), gate.tick_test_load(ms, from, to),
//! gate.tick_dynamic_status() and gate.tick_now().
use x4::lua::Lua;
use x4::{Row, math};

use super::c_api::{dt_writer, peer_links_on, started, tick_hz, wire_sealed};
use super::rate_arm::{configure, test_configure};
use super::state::STATE;
use super::status_write::write_status;

/// Bytes of the status method's buffer.
const STATUS_BYTES: usize = 512;

/// gate.tick_dynamic(min, max) (C's lua_tick_dynamic): 1 when armed; refused with peer links or wire crypto. Arming
/// installs the platform's dt write.
pub fn tick_dynamic(lua: &mut Lua) -> i32 {
    let lo = lua.number(1);
    let hi = lua.number(2);
    let ok = math::isfinite(lo)
        && math::isfinite(hi)
        && !peer_links_on()
        && !wire_sealed()
        && configure(lo, hi, started());
    if ok {
        STATE.write_dt.set(dt_writer());
    }
    lua.push_flag(ok);
    1
}

/// gate.tick_test_load(ms, from, to) (C's lua_tick_test_load): 1 when armed and the test load is set.
pub fn tick_test_load(lua: &mut Lua) -> i32 {
    let ok = STATE.armed.get() != 0 && test_configure(lua.number(1), lua.number(2), lua.number(3), started());
    lua.push_flag(ok);
    1
}

/// gate.tick_dynamic_status() (C's lua_tick_dynamic_status): the row, or nil when it does not fit 512 bytes.
pub fn tick_dynamic_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = write_status(&mut Row::begin(&mut out));
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.tick_now() (C's lua_tick_now): the rate now, the switches, the newest epoch and the session clock (in
/// millionths of a start-rate step: the same on every client at a step).
pub fn tick_now(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(tick_hz()));
    lua.push_number(STATE.switches.get() as f64);
    lua.push_number(STATE.epoch.get() as f64);
    lua.push_number(STATE.units.get() as f64);
    4
}
