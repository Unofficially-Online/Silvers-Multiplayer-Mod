//! The Lua methods gate.shape(actor, which), gate.register_dock_collider(slot, anchor, object),
//! gate.shape_lifetime(i) and gate.shape_lifetime_clear() (C's lua/shape_lua.h).
use x4::float::{floor, to_u32_c, to_u64_c};
use x4::lua::Lua;
use x4::{Address, Row, gate, registry};

use super::c_api;
use super::dock_bind::dock_bind;
use super::state::STATE;
use super::types::*;

/// Bytes of a SHAPE row (C's char out[768]).
const SHAPE_ROW_BYTES: usize = 768;
/// Bytes of a SHAPE_LIFETIME row (C's char out[384]).
const LIFETIME_ROW_BYTES: usize = 384;
/// The largest runtime ID a Lua number may name (2^41 - 1).
const RUNTIME_ID_LIMIT: f64 = 2_199_023_255_551.0;

/// A whole Lua number in low..=high.
fn whole_in(value: f64, low: f64, high: f64) -> bool {
    value.is_finite() && (low..=high).contains(&value) && floor(value) == value
}

/// The SHAPE row's record may be asked: an installed module on the UI thread, a fixture ship's record 0..1 or
/// (with the docks keyed) a dock's 0..SHAPE_RECORDS - 1, a dock's extra record only once registered.
#[allow(clippy::manual_range_contains)]
fn row_allowed(actor: f64, which: f64) -> bool {
    let capacity = f64::from(ACTOR_CAPACITY as u32);
    if STATE.installed.get() == 0 || !gate::on_frame_thread() || !whole_in(actor, 1.0, capacity) {
        return false;
    }
    let a = to_u32_c(actor);
    let dock = c_api::actor_is_dock(a);
    if !(c_api::actor_is_ship(a) || (STATE.docking.get() != 0 && dock)) {
        return false;
    }
    let last = if dock { f64::from(RECORDS as u32 - 1) } else { 1.0 };
    if which < 0.0 || which > last || floor(which) != which {
        return false;
    }
    if which < 2.0 {
        return true;
    }
    let extra = STATE.extra.at2((a - FIRST_DOCK_ACTOR) as usize, to_u32_c(which) as usize - 2);
    !extra.record.is_null()
}

/// gate.shape(actor, which): one SHAPE row, nil when not allowed (C's lua_shape).
pub fn shape(lua: &mut Lua) -> i32 {
    let (actor, which) = (lua.number(1), lua.number(2));
    if !row_allowed(actor, which) {
        lua.push_nil();
        return 1;
    }
    let (a, w) = (to_u32_c(actor), to_u32_c(which));
    let s = STATE.samples.at2(a as usize - 1, w as usize);
    let mut out = [0u8; SHAPE_ROW_BYTES];
    let length = {
        let mut row = Row::begin(&mut out);
        row.u64("tick", s.tick)
            .u64("calls", s.calls)
            .hex64("time", s.time)
            .uint("flag", s.flag)
            .hex64("due_before", s.due_before)
            .hex64("due_after", s.due_after)
            .uint("initialized", s.initialized)
            .hex64("rng_before", s.rng_before)
            .hex64("rng_after", s.rng_after)
            .u64("init_total", s.init_total)
            .u64("last_init", s.last_init);
        if c_api::actor_is_dock(a) {
            row.hex_u64("component_id", STATE.dock_ids.at((a - FIRST_DOCK_ACTOR) as usize))
                .hex64("native_due_after", s.native_due_after)
                .uint("forced", s.forced);
        }
        if w >= 2 {
            let extra = STATE.extra.at2((a - FIRST_DOCK_ACTOR) as usize, w as usize - 2);
            row.uint("scene", (w - 2) / LAYERS as u32)
                .uint("layer", (w - 2) % LAYERS as u32)
                .hex_digits("body_id", extra.body_id, 8)
                .u64("total_calls", s.total_calls)
                .uint("replaced", extra.replaced);
        }
        row.length()
    };
    lua.push_text(&out[..length as usize]);
    1
}

/// gate.register_dock_collider(slot, anchor, object): the probe binds the two docks by their runtime IDs, in
/// an admitted frame of a two-player session with the docks keyed; 1 bound (C's lua_register_dock_collider).
pub fn register_dock_collider(lua: &mut Lua) -> i32 {
    let (slot, anchor, object) = (lua.number(1), lua.number(2), lua.number(3));
    let mut bound = false;
    if gate::active()
        && gate::boot_phase() == 3
        && STATE.docking.get() != 0
        && c_api::wire_pair()
        && gate::on_frame_thread()
        && whole_in(slot, 1.0, 2.0)
        && whole_in(anchor, 1.0, RUNTIME_ID_LIMIT)
        && whole_in(object, 1.0, RUNTIME_ID_LIMIT)
    {
        let map = registry::map_loaded();
        if !map.is_null() {
            let find = |id: f64| registry::find_in(map, to_u64_c(id), registry::FIND_MODE_COMPONENT);
            let anchor = find(anchor).map_or(Address::NULL, Address::of);
            let object = find(object).map_or(Address::NULL, Address::of);
            bound = dock_bind(to_u32_c(slot), anchor, object);
        }
    }
    lua.push_number(if bound { 1.0 } else { 0.0 });
    1
}

/// gate.shape_lifetime(i): i 0 the count of SHAPE_LIFETIME rows, 1..count one row; nil off the UI thread or
/// out of range (C's lua_shape_lifetime).
pub fn shape_lifetime(lua: &mut Lua) -> i32 {
    let ordinal = lua.number(1);
    let count = STATE.lifetime_count.get();
    if !gate::on_frame_thread() || !whole_in(ordinal, 0.0, f64::from(count)) {
        lua.push_nil();
        return 1;
    }
    if ordinal == 0.0 {
        lua.push_number(f64::from(count));
        return 1;
    }
    let e = STATE.lifetimes.at(to_u32_c(ordinal) as usize - 1);
    let mut out = [0u8; LIFETIME_ROW_BYTES];
    let length = {
        let mut row = Row::begin(&mut out);
        row.u64("tick", e.tick)
            .u64("ordinal", e.ordinal)
            .uint("id", e.actor)
            .uint("which", e.which)
            .uint("seen", e.seen)
            .uint("initialized", e.initialized)
            .hex64("due_before", e.due_before);
        identity_write(&mut row, "before", &e.before);
        identity_write(&mut row, "after", &e.after);
        row.length()
    };
    lua.push_text(&out[..length as usize]);
    1
}

/// One identity as `key=present:record:holder:body_id:holder_id`.
fn identity_write(row: &mut Row, key: &str, identity: &Identity) {
    row.key(key)
        .append_uint(identity.present)
        .append_text(":")
        .append_hex_u64(identity.record.value() as u64)
        .append_text(":")
        .append_hex_u64(identity.holder.value() as u64)
        .append_text(":")
        .append_hex_digits(identity.body_id, 8)
        .append_text(":")
        .append_hex64(identity.holder_id);
}

/// gate.shape_lifetime_clear(): the ring emptied, on the UI thread only; 1 done (C's
/// lua_shape_lifetime_clear).
pub fn shape_lifetime_clear(lua: &mut Lua) -> i32 {
    let ok = gate::on_frame_thread();
    if ok {
        STATE.lifetime_count.set(0);
    }
    lua.push_number(if ok { 1.0 } else { 0.0 });
    1
}
