//! The Lua methods: gate.npc_pilot_watch(saved) picks the pilot before the load (SAVED only); npc_pilot(0)
//! answers how many NPC_PILOT rows wait, npc_pilot(n) reads row n and npc_pilot_clear() empties them (UI
//! thread).
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::state::STATE;
use super::types::{KIND_EVENT, SAVED, Sample};
use super::watch_arm::{clear, configure, failure};

/// The row text's bytes: the longest row (version 2: integer maxima, bounded names) takes 1734 with its NUL.
const ROW_BYTES: usize = 2048;

/// gate.npc_pilot_watch(saved): 1 when the pilot is watched (C's lua_npc_pilot_watch).
pub fn npc_pilot_watch(lua: &mut Lua) -> i32 {
    let saved = lua.number(1);
    let ok = saved == SAVED as f64 && configure(SAVED);
    lua.push_flag(ok);
    1
}

/// A row's fields in C's order: the call, its position, wake mask, RNG and result, then its parent and the
/// interrupt's caller (C's npc_pilot_status).
fn row_write(s: &Sample, row: &mut Row<'_>) {
    row.u64("tick", s.tick).u64("ordinal", s.ordinal).u64("end_tick", s.end_tick).uint("kind", s.kind);
    row.u64("nest", s.nest).uint("depth", s.depth).u64("enter", s.enter).u64("exit", s.exit);
    row.u64("context", s.context).hex64("saved", SAVED);
    row.chars("script", &s.script.map(|c| c as u8)).chars("after_script", &s.script_after.map(|c| c as u8));
    row.key("pc").append_u64(s.pc_before).append_text("/").append_u64(s.pc_after);
    row.text("pc_role", if s.kind == KIND_EVENT { "stored_context" } else { "execution" });
    row.key("flags").append_hex(s.flags_before).append_text("/").append_hex(s.flags_after);
    row.hex("event", s.event).text("event_role", "stored_context");
    row.key("types").append_hex(s.types[0]).append_text("/").append_hex(s.types[1]);
    row.text("payloads", "opaque").uint("mode", s.mode);
    row.key("range").append_u64(s.begin).append_text("/").append_u64(s.end);
    row.key("rng").append_hex64(s.rng_before).append_text("/").append_hex64(s.rng_after);
    row.uint("returned", s.returned).uint("after_status", s.after_status).uint("errors", s.errors);
    row.uint("parent_kind", s.parent_kind).uint("parent_status", s.parent_status);
    row.uint("parent_self", s.parent_self).hex64("parent_saved", s.parent_saved);
    row.chars("parent_name", &s.parent_name.map(|c| c as u8)).u64("parent_pc", s.parent_pc);
    row.hex_u64("parent_caller", s.parent_caller).uint("parent_caller_source", s.parent_caller_source);
    row.hex_u64("irq_caller_raw", s.irq_origin.raw).hex_u64("irq_caller", s.irq_origin.caller);
    row.uint("irq_caller_source", s.irq_origin.source);
}

/// gate.npc_pilot(ordinal): 0 the row count, n row n; nil off the UI thread, for a fraction, a negative, a
/// missing row or a row too long (counted as a failure) (C's lua_npc_pilot).
pub fn npc_pilot(lua: &mut Lua) -> i32 {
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
    let (fits, length) = {
        let mut row = Row::begin(&mut out);
        row_write(&s, &mut row);
        (row.fits(), row.length())
    };
    if !fits {
        failure();
        lua.push_nil();
        return 1;
    }
    lua.push_text(&out[..length as usize]);
    1
}

/// gate.npc_pilot_clear(): 1 when the rows were emptied (C's lua_npc_pilot_clear).
pub fn npc_pilot_clear(lua: &mut Lua) -> i32 {
    lua.push_flag(clear());
    1
}
