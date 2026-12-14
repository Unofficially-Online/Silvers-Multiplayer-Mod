//! The Lua methods gate.pilot_slot_start_foot / _suit: a continued session's slot 2..N saved on foot in a room
//! (at a post of the ship there) or out in the suit that is its hull; before its first seat; 1 kept.
use x4::float::to_u32_c;
use x4::lua::Lua;
use x4::math::{fabs, floor, isfinite};

use super::c_api;
use super::c_api::PLAYER_SLOTS;
use super::types::{AXIS_LIMIT, POSITION_LIMIT, POST_NAME_MAX, Start, StartKind};

/// The bytes of a Lua text up to its first 0, as the C reads it through the pointer.
fn c_text(text: Option<&[u8]>) -> Option<&[u8]> {
    text.map(|bytes| bytes.iter().position(|&b| b == 0).map_or(bytes, |end| &bytes[..end]))
}

/// A saved ID: exactly 16 lower-case hex digits, not zero; `out` gets the value read when every digit is one
/// (also when the count is wrong), stays untouched at a bad character (pstart_hex).
fn hex_id(text: Option<&[u8]>, out: &mut u64) -> bool {
    let mut value = 0u64;
    let mut n = 0usize;
    if let Some(text) = text {
        while n < text.len() && n < 17 {
            let c = text[n];
            if !(c.is_ascii_digit() || (b'a'..=b'f').contains(&c)) {
                return false;
            }
            let digit = if c <= b'9' { c - b'0' } else { c - b'a' + 10 };
            value = (value << 4) | u64::from(digit);
            n += 1;
        }
    }
    *out = value;
    n == 16 && value != 0
}

/// The slot of argument 1 when a start may be set for it (UI accepted, the death and foot modules armed, a whole
/// number 2..N, not seated, no start pending), else 0 (pstart_lua_slot).
fn start_slot(lua: &Lua) -> u32 {
    let slot = lua.number(1);
    if c_api::accept_ui() == 0
        || c_api::death_armed() == 0
        || c_api::foot_armed() == 0
        || !isfinite(slot)
        || floor(slot) != slot
        || slot < 2.0
        || slot > PLAYER_SLOTS as f64
    {
        return 0;
    }
    if c_api::slot_seated(to_u32_c(slot)) != 0 || c_api::start_kind(to_u32_c(slot)) != 0 {
        0
    } else {
        to_u32_c(slot)
    }
}

/// Copies a saved post name into `out`: true when it is a lower-case letter then letters, digits or '_', at most
/// POST_NAME_MAX long ("" is fine); every character is copied while one is checked (C's loop runs on).
fn post_copy(post: &[u8], out: &mut [u8; POST_NAME_MAX + 1]) -> bool {
    if post.is_empty() {
        return true;
    }
    if post.len() > POST_NAME_MAX || !post[0].is_ascii_lowercase() {
        return false;
    }
    let mut ok = true;
    for (i, &c) in post.iter().enumerate() {
        if !(c.is_ascii_lowercase() || c.is_ascii_digit() || c == b'_') {
            ok = false;
        }
        out[i] = c;
    }
    ok
}

/// Reads the saved place from Lua arguments 3..7 (x, y, z within POSITION_LIMIT, the forward axis' x and z within
/// AXIS_LIMIT) into `out` as floats: true when all five are finite and in range (each is read either way).
fn place_read(lua: &Lua, out: &mut [f32; 5]) -> bool {
    let mut ok = true;
    for (i, place) in out.iter_mut().enumerate() {
        let value = lua.number(i as i32 + 3);
        let limit = if i < 3 { POSITION_LIMIT } else { AXIS_LIMIT };
        if !isfinite(value) || fabs(value) > limit {
            ok = false;
        } else {
            *place = value as f32;
        }
    }
    ok
}

/// gate.pilot_slot_start_foot(slot, room, x, y, z, forward x, forward z[, post]): 1 kept, 0 refused.
pub fn start_foot(lua: &mut Lua) -> i32 {
    let slot = start_slot(lua);
    let mut start = Start::of(StartKind::FOOT);
    let room = c_text(lua.text(2));
    let post = c_text(lua.text(8));
    let mut ok = slot != 0 && hex_id(room, &mut start.id);
    if let Some(post) = post
        && !post_copy(post, &mut start.post)
    {
        ok = false;
    }
    if !place_read(lua, &mut start.place) {
        ok = false;
    }
    if ok {
        c_api::start_set(slot, &start);
    }
    lua.push_flag(ok);
    1
}

/// gate.pilot_slot_start_suit(slot, home): home '' none, else the saved ID of the ship the suit left; 1 kept.
pub fn start_suit(lua: &mut Lua) -> i32 {
    let slot = start_slot(lua);
    let mut start = Start::of(StartKind::SUIT);
    let home = c_text(lua.text(2));
    let ok = slot != 0 && home.is_some_and(|home| home.is_empty() || hex_id(Some(home), &mut start.id));
    if ok {
        c_api::start_set(slot, &start);
    }
    lua.push_flag(ok);
    1
}
