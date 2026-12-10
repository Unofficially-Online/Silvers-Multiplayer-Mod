//! The Lua methods gate.view_cameras, gate.view_cameras_animated and gate.view_cameras_status (C's
//! lua/view_cameras_lua.h): each under view points' view_lock once it is ready.
use x4::CText;
use x4::lua::Lua;
use x4::sync::X4Lock;

use super::{c_api, module_arm, status_write};

/// Bytes of the status buffer (C's char text[512]).
const STATUS_BYTES: usize = 512;

/// gate.view_cameras(1): arm under the lock (C's lua_view_cameras).
pub fn view_cameras(lua: &mut Lua) -> i32 {
    let mut ok = 0;
    if lua.number(1) == 1.0 && c_api::accept_ui() != 0 && c_api::view_lock_ready() != 0 {
        ok = X4Lock::at(c_api::view_lock()).plain(module_arm::module_arm);
    }
    lua.push_number(f64::from(ok));
    1
}

/// gate.view_cameras_animated(1): the animated shots' arming under the lock (C's lua_view_cameras_animated).
pub fn view_cameras_animated(lua: &mut Lua) -> i32 {
    let mut ok = 0;
    if lua.number(1) == 1.0 && c_api::accept_ui() != 0 && c_api::view_lock_ready() != 0 {
        ok = X4Lock::at(c_api::view_lock()).plain(module_arm::animated_arm);
    }
    lua.push_number(f64::from(ok));
    1
}

/// gate.view_cameras_status(): the VIEW_CAMERAS row, nil when there is none (C's lua_view_cameras_status).
pub fn view_cameras_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let write = |out: &mut [u8]| {
        let mut row = x4::Row::begin(out);
        status_write::status_write(&mut row)
    };
    let answer = if c_api::view_lock_ready() != 0 {
        X4Lock::at(c_api::view_lock()).plain(|| write(&mut out))
    } else {
        write(&mut out)
    };
    let n = c_api::status_done(CText::of(c"view_cameras_status"), &mut out, answer);
    if n > 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
    1
}
