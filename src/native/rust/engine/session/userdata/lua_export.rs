//! The Lua methods gate.userdata_view, gate.userdata_status, gate.userdata_state and gate.userdata_restore
//! (session/lua/userdata_lua.h; UI thread).
use x4::Row;
use x4::lua::Lua;

use super::c_api;
use super::documents_apply;
use super::state::STATE;
use super::state_encode;
use super::status_write;
use super::types::STATUS_BYTES;

/// gate.userdata_view(1): arm on the UI thread before the snapshot load; 1 armed, else 0 (lua_userdata_view).
pub fn userdata_view(lua: &mut Lua) -> i32 {
    let armed = lua.number(1) == 1.0 && c_api::accept_ui() && c_api::arm();
    lua.push_flag(armed);
    1
}

/// gate.userdata_status(): the USERDATA_VIEW row, '' when refused or cut (lua_userdata_status).
pub fn userdata_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = if c_api::accept_ui() {
        let mut row = Row::begin(&mut out);
        status_write::status(&mut row, STATUS_BYTES)
    } else {
        0
    };
    lua.push_text(&out[..n.max(0) as usize]);
    1
}

/// gate.userdata_state(): the saver's documents for the join package, nil when refused (lua_userdata_state).
pub fn userdata_state(lua: &mut Lua) -> i32 {
    STATE.state_text.with_mut(|out| {
        let n = if c_api::accept_ui() && STATE.armed.get() != 0 { state_encode::state(out) } else { 0 };
        if n > 0 {
            lua.push_text(&out[..n as usize]);
        } else {
            lua.push_nil();
        }
    });
    1
}

/// gate.userdata_restore(text): a joiner's documents become those, before its first tick; 1 done
/// (lua_userdata_restore).
pub fn userdata_restore(lua: &mut Lua) -> i32 {
    let text = lua.text(1);
    let done = c_api::accept_ui()
        && STATE.armed.get() != 0
        && text.is_some_and(|text| !text.contains(&0) && documents_apply::restore_state(text));
    lua.push_flag(done);
    1
}
