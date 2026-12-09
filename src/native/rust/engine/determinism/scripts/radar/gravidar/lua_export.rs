//! The Lua methods: gate.gravidar_key(), gravidar_time(), gravidar_key_status(), gravidar_watch(id, slot),
//! gravidar_watch_row(index), gravidar_watch_set(index, set), gravidar_watch_status(), gravidar_overlap([mode
//! [, 'first']]), gravidar_overlap_status(), gravidar(actor), gravidar_contacts(actor, stage).
use x4::lua::Lua;
use x4::{Ordering, Row, float, gate, math};

use super::c_api;
use super::rows_write as rows;
use super::state::STATE;
use super::switches_arm as arm;
use super::types::{ACTOR_CAPACITY, SampleCells};

/// The first Lua number past the integers a double holds exactly (2^53).
const INDEX_LIMIT: f64 = 9_007_199_254_740_992.0;

/// gate.gravidar_key(): arm the keyed applies (1 / 0).
pub fn gravidar_key(lua: &mut Lua) -> i32 {
    lua.push_flag(arm::key_arm());
    1
}

/// gate.gravidar_time(): arm the time sync (1 / 0).
pub fn gravidar_time(lua: &mut Lua) -> i32 {
    lua.push_flag(arm::time_arm());
    1
}

/// gate.gravidar_key_status(): the GRAVIDAR_KEY row, nil when refused.
pub fn gravidar_key_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1536];
    lua.push_status_row(c"gravidar_key_status", &mut out, |row| {
        if c_api::accept_ui() { rows::key_status(row) } else { 0 }
    });
    1
}

/// Argument `at` as a row index: a finite whole number in [0, 2^53) (the gate's lua_index_arg).
fn index_arg(lua: &Lua, at: i32) -> Option<u64> {
    let value = lua.number(at);
    if !value.is_finite() || !(0.0..INDEX_LIMIT).contains(&value) || math::floor(value) != value {
        return None;
    }
    Some(float::to_u64_c(value))
}

/// gate.gravidar_watch(id, slot): watch saved ID `id` (16 hex digits) at 1-based `slot`; rides the unit keying.
pub fn gravidar_watch(lua: &mut Lua) -> i32 {
    let ok = {
        let text = lua.text(1);
        let slot = lua.number(2);
        c_api::accept_ui()
            && STATE.thread.key_all.load(Ordering::Relaxed) != 0
            && arm::watch_slot_ok(slot)
            && arm::watch_add(text, float::to_u32_c(slot))
    };
    lua.push_flag(ok);
    1
}

/// gate.gravidar_watch_row(index): one watch row, nil for none.
pub fn gravidar_watch_row(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    let n = if c_api::accept_ui()
        && let Some(index) = index_arg(lua, 1)
    {
        rows::watch_row_text(index, &mut Row::begin(&mut out))
    } else {
        0
    };
    push_row(lua, &out, n);
    1
}

/// gate.gravidar_watch_set(index, set): one set of a watch row, nil for none (the row's buffer is the state's,
/// as C's static one).
pub fn gravidar_watch_set(lua: &mut Lua) -> i32 {
    let out = STATE.watch.set_text.bytes_mut();
    let n = if c_api::accept_ui()
        && let Some(index) = index_arg(lua, 1)
        && let Some(set) = index_arg(lua, 2)
        && set <= 7
    {
        rows::watch_set_text(index, set as u32, &mut Row::begin(&mut *out))
    } else {
        0
    };
    push_row(lua, out, n);
    1
}

/// gate.gravidar_watch_status(): the watch's own row, nil when refused.
pub fn gravidar_watch_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    let n = if c_api::accept_ui() { rows::watch_status(&mut Row::begin(&mut out)) } else { 0 };
    push_row(lua, &out, n);
    1
}

/// The first `n` bytes of `out` pushed, or nil for 0.
fn push_row(lua: &mut Lua, out: &[u8], n: i32) {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
}

/// gate.gravidar_overlap([mode [, 'first']]): arm the overlap (native_gate_gravidar_overlap), 'early' when no
/// mode is given; 'first' arms the candidate too; before the first admitted frame.
pub fn gravidar_overlap(lua: &mut Lua) -> i32 {
    let (mode, first) = (arm::mode_of(lua.text(1)), lua.text(2).map(|first| first == b"first"));
    let mut ok = c_api::accept_ui() && first != Some(false) && arm::overlap_arm(mode);
    if ok && first.is_some() {
        ok = arm::first_arm();
    }
    lua.push_flag(ok);
    1
}

/// gate.gravidar_overlap_status(): the GRAVIDAR_OVERLAP row, nil when refused.
pub fn gravidar_overlap_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 2048];
    lua.push_status_row(c"gravidar_overlap_status", &mut out, |row| {
        if c_api::accept_ui() { rows::overlap_status(row) } else { 0 }
    });
    1
}

/// The sample of a fixture actor named by a Lua number; None when nothing is installed, off the UI thread or not
/// a ship.
fn actor_sample(actor: f64) -> Option<&'static SampleCells> {
    if (STATE.installed.get() == 0 && STATE.restored.get() == 0)
        || !gate::on_frame_thread()
        || !actor.is_finite()
        || !c_api::actor_number_is_ship(actor)
    {
        return None;
    }
    Some(&STATE.samples[float::to_u32_c(actor).wrapping_sub(1) as usize])
}

/// gate.gravidar(actor): fixture actor `actor`'s last apply: its tick, calls, clock, scan times and words.
pub fn gravidar(lua: &mut Lua) -> i32 {
    let Some(s) = actor_sample(lua.number(1)) else {
        lua.push_nil();
        return 1;
    };
    let mut out = [0u8; 384];
    let length = {
        let mut row = Row::begin(&mut out);
        let (before, after) = (s.before.get(), s.after.get());
        row.u64("tick", s.tick.get()).u64("calls", s.calls.get()).hex64("time", s.time.get()).key("before");
        row.append_hex64(before[0]).append_text(",").append_hex64(before[1]).append_text(",");
        row.append_hex64(before[2]).key("after");
        row.append_hex64(after[0]).append_text(",").append_hex64(after[1]).append_text(",");
        row.append_hex64(after[2])
            .hex64("rng_before", s.rng_before.get())
            .hex64("rng_after", s.rng_after.get());
        row.length()
    };
    // The row is far below the buffer: the C pushes snprintf's count the same way.
    lua.push_text(&out[..length as usize]);
    1
}

/// The fixture slot (1-based) runtime ID `id` fills; 0 none.
fn slot_of(id: u64) -> u32 {
    (0..ACTOR_CAPACITY as u32)
        .find(|&j| c_api::actor_id(j) != 0 && c_api::actor_id(j) == id)
        .map_or(0, |j| j + 1)
}

/// gate.gravidar_contacts(actor, stage): set `stage` (1-8) of fixture actor `actor`'s last apply, each ID with
/// the fixture slot it fills; nil when the row does not fit.
pub fn gravidar_contacts(lua: &mut Lua) -> i32 {
    let (actor, stage) = (lua.number(1), lua.number(2));
    let sample = actor_sample(actor);
    let Some(s) =
        sample.filter(|_| stage.is_finite() && (1.0..=8.0).contains(&stage) && math::floor(stage) == stage)
    else {
        lua.push_nil();
        return 1;
    };
    let stage = float::to_u32_c(stage);
    let v = &s.contacts[stage as usize - 1];
    let mut out = [0u8; 8192];
    let length = {
        let mut row = Row::begin(&mut out);
        row.u64("tick", s.tick.get())
            .u64("calls", s.calls.get())
            .uint("stage", stage)
            .uint("present", v.present.get())
            .uint("count", v.count.get())
            .key("ids");
        if v.count.get() == 0 {
            row.append_text("-");
        }
        for i in 0..v.count.get() as usize {
            let id = v.ids.at(i);
            row.append_text(if i != 0 { "," } else { "" });
            row.append_hex64(id).append_text("/").append_uint(slot_of(id));
            if !row.fits() {
                lua.push_nil();
                return 1;
            }
        }
        row.length()
    };
    lua.push_text(&out[..length as usize]);
    1
}
