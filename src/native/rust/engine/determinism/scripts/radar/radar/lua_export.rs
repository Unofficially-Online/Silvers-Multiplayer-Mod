//! The Lua methods: gate.radar(0) answers how many radar rows wait, radar(n) reads row n and radar_clear()
//! empties them (UI thread).
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::state::STATE;
use super::types::RadarEvent;

/// The row text's bytes (C's `char out[256]`; a row needs at most about 210).
const ROW_BYTES: usize = 256;

/// gate.radar(ordinal): 0 the row count, n row n (1-based), nil off the UI thread, for a fraction, a negative
/// or a missing row (C's lua_radar).
pub fn radar(lua: &mut Lua) -> i32 {
    let ordinal = lua.number(1);
    if os::thread_id() != c_api::ui_thread()
        || !ordinal.is_finite()
        || ordinal < 0.0
        || math::floor(ordinal) != ordinal
    {
        lua.push_nil();
        return 1;
    }
    let count = STATE.event_count.get();
    if ordinal == 0.0 {
        lua.push_number(f64::from(count));
        return 1;
    }
    if ordinal > f64::from(count) {
        lua.push_nil();
        return 1;
    }
    let event = STATE.events.at(float::to_u32_c(ordinal) as usize - 1);
    let mut out = [0u8; ROW_BYTES];
    let length = {
        let mut row = Row::begin(&mut out);
        row_write(&event, &mut row);
        row.length()
    };
    lua.push_text(&out[..length as usize]);
    1
}

/// One row's fields in C's order.
fn row_write(e: &RadarEvent, row: &mut Row<'_>) {
    row.uint("id", e.actor).u64("tick", e.tick).u64("ordinal", e.ordinal).uint("source", e.source);
    row.uint("flags", e.flags).chars("script", &e.script.map(|c| c as u8));
}

/// gate.radar_clear(): the row count to 0 on the UI thread (1), else 0 (C's lua_radar_clear).
pub fn radar_clear(lua: &mut Lua) -> i32 {
    let ok = os::thread_id() == c_api::ui_thread();
    if ok {
        STATE.event_count.set(0);
    }
    lua.push_flag(ok);
    1
}
