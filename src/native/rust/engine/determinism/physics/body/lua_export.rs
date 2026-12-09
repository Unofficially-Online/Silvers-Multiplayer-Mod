//! gate.body(actor, which): a fixture ship's physics body as a BODY row, or nil.
use x4::Address;
use x4::float::{floor, to_u32_c};
use x4::lua::Lua;

use super::body_read::{body_state, runtime_id_at};
use super::c_api;

/// Bytes of the text buffer (C's `char out[1024]`).
const TEXT_BYTES: usize = 1024;

/// The BODY text of the actor's body `which`, or None for C's nil; checks in C's order (C's two compares kept).
#[allow(clippy::manual_range_contains)]
fn body_text(actor: f64, which: f64, out: &mut [u8; TEXT_BYTES]) -> bool {
    if !c_api::session_active()
        || x4::os::thread_id() != c_api::ui_thread()
        || !c_api::actor_number_is_ship(actor)
        || which < 0.0
        || which > 1.0
        || floor(which) != which
    {
        return false;
    }
    let slot = to_u32_c(actor).wrapping_sub(1);
    let object = c_api::actor_component(slot);
    if object == Address::NULL {
        return false;
    }
    let Some(id) = runtime_id_at(object) else { return false };
    id == c_api::actor_id(slot) && body_state(object, to_u32_c(which), Some(&mut out[..]))
}

/// gate.body(actor, which): the BODY text, or nil when the session, thread, actor or body does not allow it.
pub fn body(lua: &mut Lua) -> i32 {
    let actor = lua.number(1);
    let which = lua.number(2);
    let mut out = [0u8; TEXT_BYTES];
    if body_text(actor, which, &mut out) {
        let length = out.iter().position(|&byte| byte == 0).unwrap_or(TEXT_BYTES);
        lua.push_text(&out[..length]);
    } else {
        lua.push_nil();
    }
    1
}
