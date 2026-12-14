//! The Lua methods: gate.npc_cause(0 | n) and npc_trigger(0 | n) answer how many NPC_CAUSE and NPC_TRIGGER rows
//! wait or read row n (UI thread); npc_trigger_clear() empties them and the NPC_PROVENANCE rows, only outside a
//! traced run.
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::state::STATE;
use super::types::{Cause, Trigger};

/// The cause row text's bytes (C's `char out[768]`).
const CAUSE_ROW_BYTES: usize = 768;
/// The execution row text's bytes (C's `char out[1536]`).
const TRIGGER_ROW_BYTES: usize = 1536;

/// The row index asked for by Lua argument 1: Err(true) answers the count, Err(false) nil (off the UI thread, a
/// fraction, a negative or a missing row).
fn row_asked(lua: &Lua, count: u32) -> Result<usize, bool> {
    let ordinal = lua.number(1);
    if os::thread_id() != c_api::ui_thread()
        || !ordinal.is_finite()
        || ordinal < 0.0
        || math::floor(ordinal) != ordinal
    {
        return Err(false);
    }
    if ordinal == 0.0 {
        return Err(true);
    }
    if ordinal > f64::from(count) {
        return Err(false);
    }
    Ok(float::to_u32_c(ordinal) as usize - 1)
}

/// gate.npc_cause(ordinal): 0 the row count, n row n (C's lua_npc_cause).
pub fn npc_cause(lua: &mut Lua) -> i32 {
    let count = STATE.cause_count.get();
    match row_asked(lua, count) {
        Err(true) => lua.push_number(f64::from(count)),
        Err(false) => lua.push_nil(),
        Ok(index) => {
            let s = STATE.causes.at(index);
            let mut out = [0u8; CAUSE_ROW_BYTES];
            let length = {
                let mut row = Row::begin(&mut out);
                cause_write(&s, &mut row);
                row.length()
            };
            lua.push_text(&out[..length as usize]);
        }
    }
    1
}

/// One cause row's fields in C's order.
fn cause_write(s: &Cause, row: &mut Row<'_>) {
    row.u64("tick", s.tick).u64("irq", s.irq).u64("actor", s.actor).hex64("key", s.key);
    row.u64("occurrence", s.occurrence).hex64("script", s.script).u64("pc", s.pc);
    row.key("range").append_u64(s.begin).append_text("/").append_u64(s.end);
    row.hex("event", s.event).uint("mode", s.mode).uint("status", s.status);
}

/// gate.npc_trigger(ordinal): 0 the row count, n row n (C's lua_npc_trigger).
pub fn npc_trigger(lua: &mut Lua) -> i32 {
    let count = STATE.trigger_count.get();
    match row_asked(lua, count) {
        Err(true) => lua.push_number(f64::from(count)),
        Err(false) => lua.push_nil(),
        Ok(index) => {
            let s = STATE.triggers.at(index);
            let mut out = [0u8; TRIGGER_ROW_BYTES];
            let length = {
                let mut row = Row::begin(&mut out);
                trigger_write(&s, &mut row);
                row.length()
            };
            lua.push_text(&out[..length as usize]);
        }
    }
    1
}

/// One execution row's fields in C's order.
fn trigger_write(s: &Trigger, row: &mut Row<'_>) {
    row.u64("tick", s.tick).u64("ordinal", s.ordinal).u64("parent", s.parent).uint("depth", s.depth);
    row.uint("status", s.status).uint("legacy", s.legacy).hex64("key", s.key).hex64("cause", s.cause);
    row.u64("irq", s.irq).u64("step", s.step).u64("actor", s.actor).hex64("parent_key", s.parent_key);
    row.u64("visit", s.visit).u64("child", s.child).hex64("action_program", s.action_program);
    row.u64("action_pc", s.action_pc).hex_u64("type", s.action_type).hex_u64("action", s.action);
    row.hex64("program", s.program).u64("pc", s.pc).hex_u64("caller", s.caller);
    row.key("rng").append_hex64(s.before).append_text("/").append_hex64(s.after);
    row.chars("cue", &s.cue.map(|c| c as u8));
}

/// gate.npc_trigger_clear(): the cause, execution and provenance row counts to 0 on the UI thread outside a traced
/// run (1), else 0 (C's lua_npc_trigger_clear).
pub fn npc_trigger_clear(lua: &mut Lua) -> i32 {
    let ok = os::thread_id() == c_api::ui_thread()
        && c_api::trigger_current().is_null()
        && c_api::action_current().is_null()
        && c_api::foreign_depth() == 0
        && c_api::provenance_idle();
    if ok {
        STATE.cause_count.set(0);
        STATE.trigger_count.set(0);
        c_api::provenance_clear();
    }
    lua.push_flag(ok);
    1
}
