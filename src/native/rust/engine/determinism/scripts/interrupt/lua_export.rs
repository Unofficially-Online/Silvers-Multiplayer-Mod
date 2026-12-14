//! The Lua methods: gate.interrupt(0) answers how many INTERRUPT rows wait, interrupt(n) reads row n and
//! interrupt_clear() empties them (UI thread).
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::state::STATE;
use super::types::Sample;

/// The row text's bytes (C's `char out[640]`).
const ROW_BYTES: usize = 640;

/// gate.interrupt(ordinal): 0 the row count, n row n (1-based), nil off the UI thread, for a fraction, a negative
/// or a missing row (C's lua_interrupt).
pub fn interrupt(lua: &mut Lua) -> i32 {
    let ordinal = lua.number(1);
    let count = STATE.count.get();
    if os::thread_id() != c_api::ui_thread()
        || !ordinal.is_finite()
        || ordinal < 0.0
        || math::floor(ordinal) != ordinal
    {
        lua.push_nil();
        return 1;
    }
    if ordinal == 0.0 {
        lua.push_number(f64::from(count));
        return 1;
    }
    if ordinal > f64::from(count) {
        lua.push_nil();
        return 1;
    }
    let sample = STATE.samples.at(float::to_u32_c(ordinal) as usize - 1);
    let mut out = [0u8; ROW_BYTES];
    {
        let mut row = Row::begin(&mut out);
        row_write(&sample, &mut row);
    }
    let length = out.iter().position(|&b| b == 0).unwrap_or(ROW_BYTES);
    lua.push_text(&out[..length]);
    1
}

/// One row's fields in C's order.
fn row_write(e: &Sample, row: &mut Row<'_>) {
    row.u64("tick", e.tick).u64("ordinal", e.ordinal).uint("actor", e.actor).uint("kind", e.kind);
    row.hex("event", e.event);
    row.key("flags").append_hex(e.flags_before).append_text("/").append_hex(e.flags_after);
    row.chars("script", &e.script.map(|c| c as u8));
    row.u64("pc", e.pc);
    row.key("range").append_u64(e.begin).append_text("/").append_u64(e.end);
    row.uint("mode", e.mode);
    row.key("rng").append_hex64(e.rng_before).append_text("/").append_hex64(e.rng_after);
    row.key("values").append_hex(e.types[0]).append_text(":").append_hex64(e.values[0]).append_text(",");
    row.append_hex(e.types[1]).append_text(":").append_hex64(e.values[1]);
    row.hex_u64("result", e.result);
}

/// gate.interrupt_clear(): the row count to 0 on the UI thread (1), else 0 (C's lua_interrupt_clear).
pub fn interrupt_clear(lua: &mut Lua) -> i32 {
    let ok = os::thread_id() == c_api::ui_thread();
    if ok {
        STATE.count.set(0);
    }
    lua.push_flag(ok);
    1
}
