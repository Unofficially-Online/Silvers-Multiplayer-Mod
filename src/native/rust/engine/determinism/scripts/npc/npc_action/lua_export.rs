//! The Lua methods: gate.npc_action_rows() says that something drains the rows; gate.npc_action(0) answers how
//! many rows wait, npc_action(n) reads row n and npc_action_clear() empties them (UI thread).
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::state::STATE;
use super::types::Action;

/// The row text's bytes (C's `char out[1024]`).
const ROW_BYTES: usize = 1024;

/// gate.npc_action_rows(): the reader switch on; answers 1 (C's lua_npc_action_rows).
pub fn npc_action_rows(lua: &mut Lua) -> i32 {
    STATE.rows.set(1);
    lua.push_number(1.0);
    1
}

/// gate.npc_action(ordinal): 0 the row count, n row n (1-based), nil off the UI thread, for a fraction, a
/// negative or a missing row (C's lua_npc_action).
pub fn npc_action(lua: &mut Lua) -> i32 {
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
    let record = STATE.actions.at(float::to_u32_c(ordinal) as usize - 1);
    let mut out = [0u8; ROW_BYTES];
    let length = {
        let mut row = Row::begin(&mut out);
        row_write(&record, &mut row);
        row.length()
    };
    lua.push_text(&out[..length as usize]);
    1
}

/// One row's fields in C's order.
fn row_write(record: &Action, row: &mut Row<'_>) {
    let s = &record.state;
    row.u64("tick", s.tick).u64("ordinal", s.ordinal).u64("interrupt", s.interrupt).u64("step", s.step);
    row.uint("actor", s.actor).u64("parent", s.parent).uint("depth", s.depth).hex("owner", s.owner);
    row.hex64("program", s.program).u64("pc", s.pc).u64("next", s.next).hex_u64("type", s.type_);
    row.hex_u64("action", s.action).uint("chance", s.chance);
    row.key("flags").append_uint(s.flags_before).append_text("/").append_uint(s.flags_after);
    row.key("rng").append_hex64(s.before).append_text("/").append_hex64(s.after);
    row.uint("named", record.named).chars("cue", &record.cue.map(|c| c as u8));
}

/// gate.npc_action_clear(): the row count to 0 on the UI thread (1), else 0 (C's lua_npc_action_clear).
pub fn npc_action_clear(lua: &mut Lua) -> i32 {
    let ok = os::thread_id() == c_api::ui_thread();
    if ok {
        STATE.count.set(0);
    }
    lua.push_flag(ok);
    1
}
