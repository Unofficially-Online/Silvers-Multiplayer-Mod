//! Lua: gate.interrupt_faults() reads the INTERRUPT_FAULTS row, gate.interrupt_fault_row(index) one fault.
use x4::Row;
use x4::lua::Lua;
use x4::math::{floor, isfinite};

use super::{RING, c_api, status_write as status};

/// gate.interrupt_faults(): the status row, or nil.
pub fn interrupt_faults(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1024];
    let mut n = 0;
    if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status::status(&mut row);
        n = row.end();
    }
    push(lua, &out, n);
    1
}

/// gate.interrupt_fault_row(index): fault `index` of the ring, or nil.
pub fn interrupt_fault_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; 256];
    let mut n = 0;
    if c_api::accept_ui() != 0
        && isfinite(index)
        && index >= 0.0
        && index < RING as f64
        && floor(index) == index
    {
        let mut row = Row::begin(&mut out);
        if status::row(x4::float::to_u64_c(index), &mut row) {
            n = row.end();
        }
    }
    push(lua, &out, n);
    1
}

/// The row's text, or nil when there is none.
fn push(lua: &mut Lua, out: &[u8], n: i32) {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
}
