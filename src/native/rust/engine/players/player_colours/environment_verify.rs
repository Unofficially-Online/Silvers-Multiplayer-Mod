//! The target system's own Lua: whether the caller of getElapsedTime has our entries for the new statuses, run into
//! a target system's environment once when it has none yet. Every value pushed is gone at the return.
use core::ffi::c_char;

use x4::c::Opaque;
use x4::{CText, Ordering, os};

use super::c_api;
use super::state::STATE;
use super::types::{ERROR_BYTES, ERROR_KEPT, LUA_TNUMBER, LUA_TTABLE, LuaDebug};

/// Records why the HUD part is refused for the session and counts the failure.
fn refuse(why: &'static core::ffi::CStr) {
    STATE.hud_refused.set(true);
    STATE.why.set(CText::of(why));
    STATE.inject_failed.fetch_add(1, Ordering::SeqCst);
}

/// C's snprintf(pcol_error, 96, "%.*s", min(n, 80), text ? text : "?"): Lua's message, cut at 80 bytes or its NUL.
fn error_write(text: Option<&[u8]>, length: usize) {
    let precision = length.min(ERROR_KEPT);
    let source: &[u8] = text.unwrap_or(b"?");
    let kept = source.iter().take(precision).take_while(|byte| **byte != 0).count();
    STATE.error.with_mut(|room| {
        for (to, from) in room.iter_mut().zip(&source[..kept]) {
            *to = *from as c_char;
        }
        room[kept.min(ERROR_BYTES - 1)] = 0;
    });
}

/// In a target system's environment (at `top + 2`, config.relationColor[6] a table): our chunk run there with that
/// environment; true when the marker is there afterwards. Refuses the HUD part on a failure.
fn chunk_run(state: Opaque, top: i32) -> bool {
    let environment = top + 2;
    c_api::lua_settop(state, environment);
    c_api::lua_getfield(state, environment, CText::of(c"config"));
    if c_api::lua_type(state, -1) != LUA_TTABLE {
        return false;
    }
    c_api::lua_getfield(state, -1, CText::of(c"relationColor"));
    if c_api::lua_type(state, -1) != LUA_TTABLE {
        return false;
    }
    c_api::lua_rawgeti(state, -1, 6);
    if c_api::lua_type(state, -1) != LUA_TTABLE {
        return false;
    }
    c_api::lua_settop(state, environment);
    let mut failed = c_api::chunk_load(state);
    if failed == 0 {
        c_api::lua_pushvalue(state, environment);
        c_api::lua_setfenv(state, -2);
        failed = c_api::lua_pcall(state, 0, 0, 0);
    }
    if failed != 0 {
        let (text, length) = c_api::lua_message(state);
        error_write(text, length);
        refuse(c"chunk");
        return false;
    }
    c_api::lua_settop(state, environment);
    c_api::lua_getfield(state, environment, c_api::marker());
    let ok = c_api::lua_type(state, -1) == LUA_TNUMBER;
    if ok {
        STATE.injected.fetch_add(1, Ordering::SeqCst);
    } else {
        refuse(c"marker");
    }
    ok
}

/// Whether the calling function's environment holds the entries, after this call's run of the chunk when it is a
/// target system's that has none yet (pcol_hud_check).
pub fn entries_verify(state: Opaque) -> bool {
    if c_api::lua_api_ready() == 0 || state.is_null() {
        return false;
    }
    STATE.checks.fetch_add(1, Ordering::SeqCst);
    let top = c_api::lua_gettop(state);
    let mut record = LuaDebug::zeroed();
    let mut ok = false;
    // top + 1: the calling function; top + 2: its environment.
    if c_api::lua_getstack(state, 1, &mut record) != 0
        && c_api::lua_getinfo(state, CText::of(c"f"), &mut record) != 0
    {
        c_api::lua_getfenv(state, -1);
        if c_api::lua_type(state, top + 2) == LUA_TTABLE {
            c_api::lua_getfield(state, top + 2, c_api::marker());
            if c_api::lua_type(state, -1) == LUA_TNUMBER {
                ok = true;
            } else if !STATE.hud_refused.is_set() {
                ok = chunk_run(state, top);
            }
        }
    }
    c_api::lua_settop(state, top);
    ok && !STATE.hud_refused.is_set()
}

/// getElapsedTime's part before X4's own: on the UI thread while armed, the caller's environment checked and
/// hud_boxes told of the call (pcol_elapsed_hook's first part).
pub fn elapsed_note(state: Opaque) {
    if STATE.armed.is_set() && os::thread_id() == c_api::ui_thread() {
        STATE.hud_ok.swap(i32::from(entries_verify(state)), Ordering::SeqCst);
        c_api::hud_boxes_note(state);
    }
}
