//! Finding the target system's onUpdate at player_colours' getElapsedTime hook: the chunk runs once in its
//! environment and leaves X4LAN_BOXES in the registry, with the sentinel. Every value pushed is gone at the return.
use core::ffi::{CStr, c_char, c_int};

use x4::CText;
use x4::c::Opaque;

use super::c_api;
use super::state::STATE;
use super::types::{ERROR_BYTES, LUA_TFUNCTION, LUA_TNUMBER, LUA_TTABLE, MARKER, NO_REF, REGISTRY};

/// The most upvalues looked at for 'private'.
const UPVALUES_MAX: c_int = 255;

/// C's snprintf(hbox_error, 96, "%.*s", min(n, 80), text ? text : "?"): Lua's message as `message` kept it.
fn error_write(message: Option<&[u8]>) {
    let kept = message.unwrap_or(&[]);
    STATE.error.with_mut(|room| {
        for (to, from) in room.iter_mut().zip(kept) {
            *to = *from as c_char;
        }
        room[kept.len().min(ERROR_BYTES - 1)] = 0;
    });
}

/// Lua's message into the error text, and the module off for the session with `why` (C: hbox_fail).
pub fn fail(why: &'static CStr, state: Opaque) {
    error_write(c_api::lua_message(state));
    STATE.off.set(true);
    STATE.why.set(CText::of(why));
}

/// Off for the session with `why`, Lua's stack back at `top`.
fn refuse(why: &'static CStr, state: Opaque, top: c_int) {
    STATE.off.set(true);
    STATE.why.set(CText::of(why));
    c_api::lua_settop(state, top);
}

/// Whether the function at `top + 1` runs in a target system's environment (at `top + 2`: config.relationColor a
/// table); the stack is left at `top + 2`.
fn target_environment(state: Opaque, top: c_int) -> bool {
    let environment = top + 2;
    c_api::lua_getfenv(state, top + 1);
    let mut target = false;
    if c_api::lua_type(state, environment) == LUA_TTABLE {
        c_api::lua_getfield(state, environment, CText::of(c"config"));
        if c_api::lua_type(state, -1) == LUA_TTABLE {
            c_api::lua_getfield(state, -1, CText::of(c"relationColor"));
            target = c_api::lua_type(state, -1) == LUA_TTABLE;
        }
    }
    c_api::lua_settop(state, environment);
    target
}

/// The function's upvalue 'private' with its targetElements table pushed at `top + 3` (the onUpdate; other callers
/// have none); false with the stack at `top + 2`.
fn private_push(state: Opaque, top: c_int) -> bool {
    let mut found = false;
    let mut i = 1;
    while i <= UPVALUES_MAX && !found {
        let name = c_api::lua_getupvalue(state, top + 1, i);
        if name.is_null() {
            break;
        }
        if name.is(c"private") && c_api::lua_type(state, -1) == LUA_TTABLE {
            c_api::lua_getfield(state, -1, CText::of(c"targetElements"));
            found = c_api::lua_type(state, -1) == LUA_TTABLE;
            c_api::lua_settop(state, top + 3); // top + 3: private
        }
        if !found {
            c_api::lua_settop(state, top + 2);
        }
        i += 1;
    }
    found
}

/// The chunk run in the environment at `top + 2` (private kept there first); true when it left the marker and
/// X4LAN_BOXES, whose registry reference is then kept. Off for the session on a failure.
fn chunk_run(state: Opaque, top: c_int) -> bool {
    let environment = top + 2;
    c_api::lua_setfield(state, environment, CText::of(c"X4LAN_BOX_PRIVATE")); // pops private
    if c_api::chunk_load(state) != 0 {
        fail(c"chunk", state);
        c_api::lua_settop(state, top);
        return false;
    }
    c_api::lua_pushvalue(state, environment);
    c_api::lua_setfenv(state, -2);
    if c_api::lua_pcall(state, 0, 0, 0) != 0 {
        fail(c"chunk", state);
        c_api::lua_settop(state, top);
        return false;
    }
    c_api::lua_getfield(state, environment, CText::of(MARKER));
    let marked = c_api::lua_type(state, -1) == LUA_TNUMBER;
    c_api::lua_settop(state, environment);
    c_api::lua_getfield(state, environment, CText::of(c"X4LAN_BOXES"));
    if !marked || c_api::lua_type(state, -1) != LUA_TFUNCTION {
        refuse(c"marker", state, top);
        return false;
    }
    STATE.reference.set(c_api::lua_ref(state, REGISTRY)); // pops the function
    c_api::lua_settop(state, top);
    if STATE.reference.get() < 0 {
        STATE.reference.set(NO_REF);
        STATE.off.set(true);
        STATE.why.set(CText::of(c"ref"));
        return false;
    }
    true
}

/// player_colours' getElapsedTime hook (UI thread): a new target system's state gets the chunk and its sentinel;
/// the kept one notes the step it was seen in (C: hbox_note).
pub fn note(state: Opaque) {
    if !STATE.armed.is_set()
        || STATE.off.is_set()
        || state.is_null()
        || c_api::lua_api_ready() == 0
        || c_api::boxes_api_ready() == 0
    {
        return;
    }
    STATE.notes.bump();
    if state == STATE.lua.get() && STATE.reference.get() != NO_REF {
        STATE.seen_tick.set(c_api::issued_tick());
        return;
    }
    let top = c_api::lua_gettop(state);
    if !c_api::caller_push(state) {
        c_api::lua_settop(state, top);
        return;
    } // top + 1: the caller
    if !target_environment(state, top) || !private_push(state, top) {
        c_api::lua_settop(state, top);
        return;
    }
    if !chunk_run(state, top) {
        return;
    }
    // The state's end forgets it (the sentinel's __gc); without the sentinel the state is never kept.
    let mut generation = STATE.generation.get().wrapping_add(1);
    let data = x4::Address::new(core::ptr::from_mut(&mut generation) as usize);
    if c_api::lua_cpcall(state, Some(c_api::sentinel_make_function()), data) != 0 {
        fail(c"sentinel", state);
        STATE.reference.set(NO_REF);
        c_api::lua_settop(state, top);
        return;
    }
    c_api::lua_settop(state, top);
    STATE.generation.set(generation);
    STATE.lua.set(state);
    STATE.seen_tick.set(c_api::issued_tick());
    STATE.injected.bump();
    STATE.why.set(CText::of(c"-"));
}
