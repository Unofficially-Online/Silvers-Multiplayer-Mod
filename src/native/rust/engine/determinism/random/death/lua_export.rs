//! gate.death(i), gate.death_clear(), gate.death_all(), gate.wreck_clock(first, last),
//! gate.wreck_clock_row(i), gate.death_all_row(i) and gate.death_all_status().
use x4::c::c_int;
use x4::float::{floor, to_u32_c, to_u64_c};
use x4::lua::Lua;
use x4::{Row, gate};

use super::state::STATE;
use super::status_write::{all_row_write, all_status_write, event_write, wreck_row_write};
use super::{c_api, pose_record, slots_install};

/// The first double past the integers a Lua number holds exactly (2^53).
const EXACT_LIMIT: f64 = 9_007_199_254_740_992.0;
/// The last tick gate.wreck_clock takes, exclusive.
const TICK_LIMIT: f64 = 1e9;

/// gate.death(i): i 0 the count of recorded fixture kills; 1..count one kill as text; else nil.
pub fn death(lua: &mut Lua) -> i32 {
    let ordinal = lua.number(1);
    if !gate::on_frame_thread() || !ordinal.is_finite() || ordinal < 0.0 || floor(ordinal) != ordinal {
        lua.push_nil();
        return 1;
    }
    if ordinal == 0.0 {
        lua.push_number(f64::from(STATE.event_count.get()));
        return 1;
    }
    if ordinal > f64::from(STATE.event_count.get()) {
        lua.push_nil();
        return 1;
    }
    let event = &STATE.events[to_u32_c(ordinal) as usize - 1];
    let mut out = [0u8; 256];
    let n = {
        let mut row = Row::begin(&mut out);
        event_write(event, &mut row);
        row.length()
    };
    lua.push_text(&out[..n as usize]);
    1
}

/// gate.death_clear(): the fixture's records emptied (the UI thread only); 1 when done.
pub fn death_clear(lua: &mut Lua) -> i32 {
    let ok = gate::on_frame_thread();
    if ok {
        STATE.event_count.set(0);
    }
    lua.push_flag(ok);
    1
}

/// gate.death_all(): native_gate_death_rng = 'all', after the boot install.
pub fn death_all(lua: &mut Lua) -> i32 {
    lua.push_flag(gate::accept_frame_thread() && slots_install::all_arm());
    1
}

/// gate.wreck_clock(first, last): the WRECK_CLOCK rows of ticks first..last (native_gate_wreck_clock_rows).
pub fn wreck_clock(lua: &mut Lua) -> i32 {
    let (a, b) = (lua.number(1), lua.number(2));
    lua.push_flag(
        gate::accept_frame_thread()
            && a.is_finite()
            && b.is_finite()
            && a >= 1.0
            && b >= a
            && b < TICK_LIMIT
            && pose_record::arm(to_u64_c(a), to_u64_c(b)),
    );
    1
}

/// A row by a Lua index (a whole number from 0 below 2^53) into a buffer of `N` bytes, or nil.
fn row_by_index<const N: usize>(lua: &mut Lua, write: fn(u64, &mut Row<'_>) -> c_int) -> i32 {
    let index = lua.number(1);
    let mut out = [0u8; N];
    let mut n = 0;
    if gate::accept_frame_thread()
        && index.is_finite()
        && (0.0..EXACT_LIMIT).contains(&index)
        && floor(index) == index
    {
        let mut row = Row::begin(&mut out);
        n = write(to_u64_c(index), &mut row);
    }
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.wreck_clock_row(i): WRECK_CLOCK row i, or nil (C's 300-byte buffer).
pub fn wreck_clock_row(lua: &mut Lua) -> i32 {
    row_by_index::<300>(lua, wreck_row_write)
}

/// gate.death_all_row(i): DEATH_ALL_ROW row i, or nil (C's 256-byte buffer).
pub fn death_all_row(lua: &mut Lua) -> i32 {
    row_by_index::<256>(lua, all_row_write)
}

/// gate.death_all_status(): the DEATH_ALL row through srow_done, or nil (C's 256-byte buffer).
pub fn death_all_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 256];
    let ui = gate::accept_frame_thread();
    let n = c_api::status_done(&mut out, ui, |row| {
        all_status_write(row);
        row.end()
    });
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
