//! The Lua methods: gate.highway_players() and gate.highway_players_status().
use x4::lua::Lua;

use super::c_api::{accept_ui, arm};
use super::status_write::write_status;

/// Bytes of the status row's buffer (C's `char out[1024]`).
const STATUS_BYTES: usize = 1024;

/// gate.highway_players(): the kept C arming, before the snapshot load; 1 armed.
pub fn highway_players(lua: &mut Lua) -> i32 {
    let armed = accept_ui() && arm();
    lua.push_flag(armed);
    1
}

/// gate.highway_players_status(): the HIGHWAY_PLAYERS row, or nil.
pub fn highway_players_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    lua.push_status_row(
        c"highway_players_status",
        &mut out,
        |row| {
            if accept_ui() { write_status(row) } else { 0 }
        },
    );
    1
}
