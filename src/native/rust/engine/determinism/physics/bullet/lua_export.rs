//! The probe reads rows by one-based ordinal. Ordinal zero asks for the count.
use x4::lua::Lua;
use x4::{Row, float, gate, math};

use super::c_api;

/// Return the count, a full diagnostic row, or nil for invalid requests.
pub fn event(lua: &mut Lua) -> i32 {
    let ordinal = lua.number(1);
    if !gate::on_frame_thread() || !ordinal.is_finite() || ordinal < 0.0 || math::floor(ordinal) != ordinal {
        lua.push_nil();
    } else if ordinal == 0.0 {
        lua.push_number(f64::from(c_api::EVENT_COUNT.get()));
    } else if ordinal > f64::from(c_api::EVENT_COUNT.get()) {
        lua.push_nil();
    } else {
        push_event(lua, float::to_u32_c(ordinal) - 1);
    }
    1
}

/// Write the fields in the probe's wire order, preserving both time words as hex.
fn push_event(lua: &mut Lua, index: u32) {
    let record = c_api::record(index);
    let e = record.fields();
    let mut out = [0; 512];
    let mut row = Row::begin(&mut out);
    row.uint("id", e.actor.get());
    row.uint("slot", e.slot.get());
    row.u64("tick", e.tick.get());
    row.u64("spawn", e.spawn.get());
    row.u64("call", e.call.get());
    row.uint("created", e.created.get());
    row.hex64("rng_before", e.before.get());
    row.hex64("rng_after", e.after.get());
    row.hex64("check_before", e.check_before.get());
    row.hex64("check_after", e.check_after.get());
    row.int("hits_before", e.hits_before.get());
    row.int("hits_after", e.hits_after.get());
    let length = row.length() as usize;
    lua.push_text(&out[..length]);
}

/// Reset only the event count on the frame thread.
pub fn clear(lua: &mut Lua) -> i32 {
    let allowed = gate::on_frame_thread();
    if allowed {
        c_api::EVENT_COUNT.set(0);
    }
    lua.push_flag(allowed);
    1
}
