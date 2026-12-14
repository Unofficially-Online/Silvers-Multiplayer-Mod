//! The Lua surface (C's virtual_players_lua.h): gate.virtual_players(mode[, tick]) and its measurement rows. Every
//! row is nil when it is empty, the call is not the UI's or the module is not armed.
use core::ffi::c_int;

use x4::lua::Lua;
use x4::{CText, Row, float, math};

use super::c_api;
use super::observe_arm;
use super::state::STATE;
use super::status_write;
use super::types::class;

/// Bytes of the status row's buffer (C's char out[1024]).
const STATUS_BYTES: usize = 1024;
/// Bytes of the regions' and the census' buffers.
const LARGE_BYTES: usize = 4096;
/// Bytes of the undeclared bytes' and the hashes' buffers.
const MEDIUM_BYTES: usize = 2048;
/// Bytes of the neighbours' and the raw bytes' buffers.
const SMALL_BYTES: usize = 1024;

/// The first `n` bytes pushed, nil for 0.
fn push_row(lua: &mut Lua, out: &[u8], n: c_int) -> i32 {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}

/// A row written by `write` when the call is the UI's and the module armed.
fn row_of<const N: usize>(lua: &mut Lua, write: impl FnOnce(&mut Row<'_>) -> c_int) -> i32 {
    let mut out = [0u8; N];
    let n = if c_api::accept_ui() != 0 && STATE.armed.get() != 0 {
        let mut row = Row::begin(&mut out);
        write(&mut row)
    } else {
        0
    };
    push_row(lua, &out, n)
}

/// gate.virtual_players(mode[, tick]) (lua_virtual_players): 'observe' (read-only) or 'construct' at an admitted
/// tick (2..18000); 1 when armed.
pub fn virtual_players(lua: &mut Lua) -> i32 {
    let (observe, construct) = match lua.text(1) {
        Some(mode) => (mode == b"observe", mode == b"construct"),
        None => (false, false),
    };
    let tick = lua.number(2);
    let ok = if observe {
        c_api::spike_mode() == 0 && observe_arm::arm()
    } else if construct {
        math::isfinite(tick) && math::floor(tick) == tick && c_api::spike_arm(float::to_u64_c(tick))
    } else {
        false
    };
    lua.push_flag(ok);
    1
}

/// gate.virtual_players_status() (lua_virtual_players_status): the status row through srow_done.
pub fn virtual_players_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if c_api::accept_ui() != 0 {
        let mut row = Row::begin(&mut out);
        status_write::status(&mut row)
    } else {
        0
    };
    let n = c_api::status_done(CText::of(c"virtual_players_status"), &mut out, answer);
    push_row(lua, &out, n)
}

/// gate.virtual_players_regions() (lua_virtual_players_regions): name:class:changes:first:last per region.
pub fn virtual_players_regions(lua: &mut Lua) -> i32 {
    row_of::<LARGE_BYTES>(lua, status_write::regions_text)
}

/// gate.virtual_players_undeclared() (lua_virtual_players_undeclared): the undeclared guard bytes that changed.
pub fn virtual_players_undeclared(lua: &mut Lua) -> i32 {
    row_of::<MEDIUM_BYTES>(lua, status_write::undeclared_text)
}

/// gate.virtual_players_neighbours() (lua_virtual_players_neighbours): name:passes with a change per neighbour.
pub fn virtual_players_neighbours(lua: &mut Lua) -> i32 {
    row_of::<SMALL_BYTES>(lua, status_write::neighbours_text)
}

/// gate.virtual_players_map() (lua_virtual_players_map): the InputMapping census, nil until a pass took it.
pub fn virtual_players_map(lua: &mut Lua) -> i32 {
    let mut out = [0u8; LARGE_BYTES];
    let n = if c_api::accept_ui() != 0 && STATE.armed.get() != 0 && STATE.census_done.get() != 0 {
        let mut row = Row::begin(&mut out);
        status_write::census_text(&mut row)
    } else {
        0
    };
    push_row(lua, &out, n)
}

/// gate.virtual_players_hashes() (lua_virtual_players_hashes): name:fnv64 per region of the last pass.
pub fn virtual_players_hashes(lua: &mut Lua) -> i32 {
    row_of::<MEDIUM_BYTES>(lua, status_write::hashes_text)
}

/// gate.virtual_players_raw(class) (lua_virtual_players_raw): 'config' or 'option' bytes of the last pass as hex.
pub fn virtual_players_raw(lua: &mut Lua) -> i32 {
    let cls = match lua.text(1) {
        Some(b"config") => class::CONFIG,
        Some(b"option") => class::OPTION,
        _ => 0,
    };
    let mut out = [0u8; SMALL_BYTES];
    let mut n = 0;
    if cls != 0 && c_api::accept_ui() != 0 && STATE.armed.get() != 0 {
        n = status_write::raw_text(cls, &mut out);
    }
    push_row(lua, &out, n)
}
