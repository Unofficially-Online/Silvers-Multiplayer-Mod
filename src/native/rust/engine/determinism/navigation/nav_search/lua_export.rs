//! gate.nav_search(mode, rate), gate.nav_search_watch(from, to) and gate.nav_search_status() (C's
//! lua/nav_search_lua.h). The probe calls them on the UI thread, on every client, before the first admitted frame.
use x4::gate;
use x4::lua::Lua;

use super::c_api;
use super::search_arm::{arm, watch_arm};
use super::state::STATE;
use super::status_write::status_write;
use super::types::STATUS_BYTES;

/// gate.nav_search(mode, rate): 1 when armed ('steps' stops a search after a count of its steps, 'observe' keeps
/// X4's clock and counts; rate: steps a second of its limit, absent: the built-in rate).
pub fn nav_search(lua: &mut Lua) -> i32 {
    let armed = {
        let name = lua.text(1).filter(|text| !text.is_empty());
        arm(name, lua.number(2))
    };
    lua.push_number(f64::from(u8::from(armed)));
    1
}

/// gate.nav_search_watch(from, to): 1 when the watch is armed; its rows then go to the crash notes.
pub fn nav_search_watch(lua: &mut Lua) -> i32 {
    let ok = watch_arm(lua.number(1), lua.number(2));
    if ok {
        STATE.sink.set(Some(c_api::note_write));
    }
    lua.push_number(f64::from(u8::from(ok)));
    1
}

/// gate.nav_search_status(): the NAV_SEARCH status row, or nil (off the UI thread too).
pub fn nav_search_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = if gate::accept_frame_thread() {
        let mut row = x4::Row::begin(&mut out);
        status_write(&mut row);
        row.end()
    } else {
        0
    };
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
