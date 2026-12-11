//! The Lua methods: gate.nested_action(0) answers how many NESTED_ACTION rows wait, nested_action(n) reads row n
//! and nested_action_clear() empties them (UI thread).
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::state::STATE;
use super::types::Sample;

/// The row text's bytes (C's `char out[512]`).
const ROW_BYTES: usize = 512;

/// gate.nested_action(ordinal): 0 the row count, n row n (1-based), nil off the UI thread, for a fraction, a
/// negative or a missing row (C's lua_nested_action).
pub fn nested_action(lua: &mut Lua) -> i32 {
    let ordinal = lua.number(1);
    if os::thread_id() != c_api::ui_thread()
        || !ordinal.is_finite()
        || ordinal < 0.0
        || math::floor(ordinal) != ordinal
    {
        lua.push_nil();
        return 1;
    }
    let count = STATE.count.get();
    if ordinal == 0.0 {
        lua.push_number(f64::from(count));
        return 1;
    }
    if ordinal > f64::from(count) {
        lua.push_nil();
        return 1;
    }
    let s = STATE.actions.at(float::to_u32_c(ordinal) as usize - 1);
    let mut out = [0u8; ROW_BYTES];
    let length = {
        let mut row = Row::begin(&mut out);
        row_write(&s, &mut row);
        row.length()
    };
    lua.push_text(&out[..length as usize]);
    1
}

/// One row's fields in C's order.
fn row_write(s: &Sample, row: &mut Row<'_>) {
    row.u64("tick", s.tick).u64("ordinal", s.ordinal).u64("interrupt", s.interrupt).u64("step", s.step);
    row.uint("actor", s.actor).u64("parent", s.parent).uint("depth", s.depth).hex("owner", s.owner);
    row.hex64("program", s.program).u64("pc", s.pc).u64("next", s.next).hex_u64("type", s.type_);
    row.hex_u64("action", s.action).uint("chance", s.chance);
    row.key("flags").append_uint(s.flags_before).append_text("/").append_uint(s.flags_after);
    row.key("rng").append_hex64(s.before).append_text("/").append_hex64(s.after);
}

/// gate.nested_action_clear(): the row count to 0 on the UI thread (1), else 0 (C's lua_nested_action_clear).
pub fn nested_action_clear(lua: &mut Lua) -> i32 {
    let ok = os::thread_id() == c_api::ui_thread();
    if ok {
        STATE.count.set(0);
    }
    lua.push_flag(ok);
    1
}
