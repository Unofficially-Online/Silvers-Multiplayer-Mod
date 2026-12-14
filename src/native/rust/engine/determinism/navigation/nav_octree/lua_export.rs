//! UI controls, wire admission and diagnostics for navigation octrees.
use x4::Row;
use x4::c::flag;
use x4::float::{to_u32_c, to_u64_c};
use x4::lua::Lua;
use x4::math::floor;

use super::types::{AGREED, CLIENTS, DEADLINE, MAX_DELAY, OBSERVE, OFF, PILOTS, REPORT_BYTES, SYNC};
use super::{c_api, report_encode, reports_apply, rows_write, status_write};

/// Push a counted string, or nil for the C routine's zero answer.
fn push(lua: &mut Lua, bytes: &[u8], length: i32) -> i32 {
    if length == 0 {
        lua.push_nil();
    } else {
        lua.push_text(&bytes[..length as usize]);
    }
    1
}

/// Validate the mode, optional deadline and binary snapshot switch before arming.
pub fn arm(lua: &mut Lua) -> i32 {
    let name = lua.text(1);
    let delay = lua.number(2);
    let mode = match name {
        Some(b"observe") => OBSERVE,
        Some(b"sync") => SYNC,
        Some(b"deadline") => DEADLINE,
        Some(b"agreed") => AGREED,
        _ => OFF,
    };
    let ticks = if mode == DEADLINE
        && delay.is_finite()
        && (1.0..=f64::from(MAX_DELAY)).contains(&delay)
        && floor(delay) == delay
    {
        to_u32_c(delay)
    } else {
        0
    };
    let snapshot = lua.number(3);
    let armed = mode != OFF
        && (mode != DEADLINE || ticks != 0)
        && (snapshot == 0.0 || snapshot == 1.0)
        && super::installation_run::arm(mode, ticks, flag(snapshot == 1.0));
    lua.push_flag(armed);
    1
}

/// Return the status row through the probe's status accounting.
pub fn status(lua: &mut Lua) -> i32 {
    let mut out = [0; 6144];
    lua.push_status_row(c"nav_octree_status", &mut out, |row| {
        if c_api::accept_ui() == 0 {
            return 0;
        }
        rows_write::locked(|| status_write::write(row));
        row.end()
    });
    1
}

/// The wire's hexadecimal report, absent when every assigned index has been shown.
pub fn report(lua: &mut Lua) -> i32 {
    let mut out = [0; 2 * REPORT_BYTES + 1];
    let n = if c_api::accept_ui() != 0 { report_encode::report(&mut out) } else { 0 };
    push(lua, &out, n)
}

/// Mask slots that were missing when the admitted blobs were proposed, also used by nav_mesh.
pub fn silent_slots(clients: u32, tick: u64) -> u32 {
    let lag = u64::from(c_api::lookahead()) + 1;
    let Some(proposed) = tick.checked_sub(lag) else {
        return 0;
    };
    let mut silent = 0;
    for slot in 1..=clients.min(PILOTS) {
        if c_api::present(slot, proposed) == 0 {
            silent |= 1 << (slot - 1);
        }
    }
    silent
}

/// Admit each slot's payload with its presence at proposal time and return the agreement receipt.
pub fn agree(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let clients = lua.number(2);
    let payloads = lua.text_c(3);
    let mut out = [0; 160];
    let n = if c_api::accept_ui() != 0
        && tick.is_finite()
        && tick >= 0.0
        && floor(tick) == tick
        && clients.is_finite()
        && floor(clients) == clients
        && (1.0..=f64::from(CLIENTS)).contains(&clients)
        && clients == f64::from(c_api::clients())
    {
        let tick = to_u64_c(tick);
        let clients = to_u32_c(clients);
        reports_apply::agree(tick, clients, payloads, silent_slots(clients, tick), &mut out)
    } else {
        0
    };
    push(lua, &out, n)
}

/// Check the exact Lua integer range before reading either ring.
fn row(lua: &mut Lua, lookup: bool) -> i32 {
    let index = lua.number(1);
    let mut out = [0; 256];
    let n = if c_api::accept_ui() != 0
        && index.is_finite()
        && (0.0..9007199254740992.0).contains(&index)
        && floor(index) == index
    {
        let index = to_u64_c(index);
        if lookup {
            rows_write::lookup(index, || Row::begin(&mut out))
        } else {
            rows_write::shown(index, || Row::begin(&mut out))
        }
    } else {
        0
    };
    push(lua, &out, n)
}

/// Read one lookup or invalidation row.
pub fn lookup(lua: &mut Lua) -> i32 {
    row(lua, true)
}

/// Read one publication row.
pub fn shown(lua: &mut Lua) -> i32 {
    row(lua, false)
}
