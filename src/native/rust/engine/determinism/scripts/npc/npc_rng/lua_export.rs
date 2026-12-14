//! The Lua methods of the experiment: gate.npc_exec(0) answers how many NPC_EXEC rows wait, npc_exec(n) reads row
//! n and npc_exec_clear() empties them (UI thread).
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::state::STATE;
use super::types::ExecSample;

/// The row text's bytes (C's `char out[1024]`).
const ROW_BYTES: usize = 1024;

/// gate.npc_exec(ordinal): 0 the row count, n row n (1-based), nil off the UI thread, for a fraction, a negative
/// or a missing row (C's lua_npc_exec).
pub fn npc_exec(lua: &mut Lua) -> i32 {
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
    let s = STATE.samples.at(float::to_u32_c(ordinal) as usize - 1);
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
fn row_write(s: &ExecSample, row: &mut Row<'_>) {
    row.u64("tick", s.tick).u64("ordinal", s.ordinal).u64("parent", s.parent).uint("depth", s.depth);
    row.hex64("key", s.key).u64("call", s.call).hex64("program", s.program).u64("pc", s.pc);
    row.hex64("before", s.before).hex64("scoped", s.scoped).hex64("after", s.after);
    row.hex64("restored", s.restored).chars("cue", &s.cue.map(|c| c as u8));
}

/// gate.npc_exec_clear(): the row count to 0 on the UI thread (1), else 0 (C's lua_npc_exec_clear).
pub fn npc_exec_clear(lua: &mut Lua) -> i32 {
    let ok = os::thread_id() == c_api::ui_thread();
    if ok {
        STATE.count.set(0);
    }
    lua.push_flag(ok);
    1
}
