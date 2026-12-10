//! gate.gate_sweep() and gate.gate_sweep_status() (C's lua/gate_sweep_lua.h).
use x4::gate;
use x4::lua::Lua;

use super::status_write::status_write;
use super::sweep_arm::arm;

/// Bytes of the status method's buffer (C's `char out[256]`).
const STATUS_BYTES: usize = 256;

/// gate.gate_sweep(): 1 when armed (the UI thread only).
pub fn gate_sweep(lua: &mut Lua) -> i32 {
    let armed = gate::accept_frame_thread() && arm();
    lua.push_number(f64::from(u8::from(armed)));
    1
}

/// gate.gate_sweep_status(): the GATE_SWEEP row, or nil (off the UI thread too).
pub fn gate_sweep_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = if gate::accept_frame_thread() {
        let mut row = x4::Row::begin(&mut out);
        status_write(&mut row);
        row.end()
    } else {
        0
    };
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
