//! The Lua method: gate.npc_provenance(0) answers how many NPC_PROVENANCE rows wait and npc_provenance(n)
//! reads row n (UI thread). gate.npc_trigger_clear() empties them.
use x4::lua::Lua;
use x4::{Row, float, math, os};

use super::c_api;
use super::guards_read::failure;
use super::state::STATE;
use super::types::{Link, Sample};

/// The row text's bytes (C's `char out[8192]`).
const ROW_BYTES: usize = 8192;
/// The names of a row's links, in its order.
const LINK_NAMES: [&str; 4] = ["parent", "template", "root", "namespace"];
/// The cue states whose time is the action block's (running, then running).
const ACTION_BLOCK: (u32, u32) = (2, 2);
/// The cue states whose time is the waiting time (waiting, then waiting).
const WAITING: (u32, u32) = (1, 1);

/// gate.npc_provenance(ordinal): 0 the row count, n row n; nil off the UI thread, for a fraction, a negative,
/// a missing row or a row too long (then a failure) (C's lua_npc_provenance).
pub fn npc_provenance(lua: &mut Lua) -> i32 {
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
    let s = STATE.samples.at(float::to_u32_c(ordinal) as usize - 1);
    let mut out = [0u8; ROW_BYTES];
    let length = {
        let mut row = Row::begin(&mut out);
        row_write(&s, &mut row);
        row.fits().then(|| row.length())
    };
    match length {
        Some(length) => lua.push_text(&out[..length as usize]),
        None => {
            failure();
            lua.push_nil();
        }
    }
    1
}

/// The event's name.
fn event_name(event: u32) -> &'static str {
    match event {
        x4::data::event::MD_OBJECT_SIGNALLED => "object_signalled",
        x4::data::event::MD_CUE_SIGNALLED => "cue_signalled",
        _ => "unresolved",
    }
}

/// What the cue's activation time is, by its state and target state.
fn time_role(state: u32, pending: u32) -> &'static str {
    match (state, pending) {
        ACTION_BLOCK => "action_block_time",
        WAITING => "waiting_time",
        _ => "state_time",
    }
}

/// A link as `token:name`.
fn link_append(row: &mut Row<'_>, link: &Link) {
    row.append_u64(link.token).append_text(":").append_chars(&link.name.map(|c| c as u8));
}

/// One row's fields in C's order.
fn row_write(s: &Sample, row: &mut Row<'_>) {
    row.u64("tick", s.tick).u64("trigger", s.trigger).uint("flags", s.flags).uint("depth", s.depth);
    row.key("cue");
    link_append(row, &s.cue);
    row.key("state").append_uint(s.state).append_text("/").append_uint(s.pending);
    row.uint("block", s.block).hex64("time", s.time).text("time_role", time_role(s.state, s.pending));
    row.hex("event", s.event).text("event_name", event_name(s.event));
    for (name, link) in LINK_NAMES.iter().zip(&s.links) {
        row.key(name);
        link_append(row, link);
    }
    row.key("ancestry");
    if s.ancestry_count == 0 {
        row.append_text("none");
    }
    for (i, link) in s.ancestry.iter().take(s.ancestry_count as usize).enumerate() {
        row.append_text(if i != 0 { "," } else { "" });
        link_append(row, link);
    }
    row.key("values");
    for (i, value) in s.values.iter().enumerate() {
        row.append_text(if i != 0 { "," } else { "" });
        row.append_hex(value.tag).append_text(":").append_uint(value.kind).append_text(":");
        row.append_hex64(value.value);
    }
    row.uint("owner_kind", s.owner_kind).uint("owner_status", s.owner_status);
    row.key("owner");
    link_append(row, &s.owner);
    row.hex64("owner_saved", s.owner_saved).u64("owner_pc", s.owner_pc);
    row.hex_u64("owner_type", s.owner_type).hex_u64("owner_action", s.owner_action);
    row.hex_u64("owner_caller", s.owner_caller).hex_u64("owner_caller_raw", s.owner_caller_raw);
    row.uint("owner_caller_source", s.owner_caller_source);
}
