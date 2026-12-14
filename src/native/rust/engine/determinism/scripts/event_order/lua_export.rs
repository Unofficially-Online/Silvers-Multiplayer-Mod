//! Lua methods for arming delivery order, choosing a census window and reading the retained rows.
use x4::lua::Lua;
use x4::{Row, float, gate, math};

use super::{entry_install, rows_record, status_write};

/// gate.event_order enables the delivery ordering.
pub fn arm(lua: &mut Lua) -> i32 {
    lua.push_flag(entry_install::arm());
    1
}

/// gate.event_order_status always completes the status protocol, even off the UI thread.
pub fn status(lua: &mut Lua) -> i32 {
    lua.push_status_row(c"event_order_status", &mut [0; 768], |row| {
        if !gate::accept_frame_thread() {
            return 0;
        }
        status_write::status(row);
        row.end()
    });
    1
}

/// gate.event_rows has a fixed 600-tick input bound in addition to the C arm limit.
pub fn rows(lua: &mut Lua) -> i32 {
    let ticks = lua.number(1);
    let from = lua.number(2);
    lua.push_flag(
        ticks.is_finite()
            && (0.0..=600.0).contains(&ticks)
            && math::floor(ticks) == ticks
            && from.is_finite()
            && (0.0..=4294967295.0).contains(&from)
            && math::floor(from) == from
            && rows_record::arm(float::to_u32_c(ticks), float::to_u64_c(from)),
    );
    1
}

/// gate.event_order_row returns nil for invalid or unpublished indices and for a truncated row.
pub fn entry(lua: &mut Lua) -> i32 {
    let number = lua.number(1);
    if gate::accept_frame_thread()
        && number.is_finite()
        && (0.0..9007199254740992.0).contains(&number)
        && math::floor(number) == number
    {
        let index = float::to_u64_c(number);
        if let Some(evicted) = status_write::evicted(index) {
            let mut out = [0; 384];
            let mut row = Row::begin(&mut out);
            status_write::entry(&mut row, index, evicted);
            let n = row.end();
            if n != 0 {
                lua.push_text(&out[..n as usize]);
                return 1;
            }
        }
    }
    lua.push_nil();
    1
}
