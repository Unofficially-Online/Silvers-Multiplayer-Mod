//! The Lua methods: gate.gravidar_posts(), gravidar_posts_probe(unit, contact), gravidar_posts_status(),
//! gravidar_post_row(index).
use core::sync::atomic::Ordering;

use x4::lua::Lua;
use x4::{Row, float, gate, math};

use super::c_api;
use super::posts_arm::arm;
use super::state::STATE;
use super::{rows_write as rows, status_write as status};

/// Highest row index a Lua number can name exactly (2^53).
const INDEX_LIMIT: f64 = 9_007_199_254_740_992.0;
/// Hex digits of a saved ID.
const ID_DIGITS: usize = 16;

/// gate.gravidar_posts(): arm the rows; it rides the unit keying.
pub fn gravidar_posts(lua: &mut Lua) -> i32 {
    lua.push_flag(arm(c_api::key_all() != 0));
    1
}

/// One 16-digit lowercase hex ID of the probe's arguments; None when it is not one or is zero.
fn parse_id(text: Option<&[u8]>) -> Option<u64> {
    let text = text?;
    if text.len() != ID_DIGITS {
        return None;
    }
    let mut value = 0u64;
    for &c in text {
        let digit = match c {
            b'0'..=b'9' => c - b'0',
            b'a'..=b'f' => c - b'a' + 10,
            _ => return None,
        };
        value = (value << 4) | u64::from(digit);
    }
    if value == 0 { None } else { Some(value) }
}

/// gate.gravidar_posts_probe(unit, contact): 16 hex digits each (saved IDs), before the first admitted frame.
pub fn gravidar_posts_probe(lua: &mut Lua) -> i32 {
    let mut ids = [0u64; 2];
    let mut ok = c_api::accept_ui() != 0 && gate::tick() == 0;
    for (a, slot) in ids.iter_mut().enumerate() {
        if !ok {
            break;
        }
        match parse_id(lua.text(a as i32 + 1)) {
            Some(id) => *slot = id,
            None => ok = false,
        }
    }
    if ok {
        STATE.probe_unit.set(ids[0]);
        STATE.probe_contact.set(ids[1]);
        STATE.probe_runtime.set(0);
    }
    lua.push_flag(ok);
    1
}

/// gate.gravidar_posts_status(): the status row.
pub fn gravidar_posts_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 448];
    lua.push_status_row(c"gravidar_posts_status", &mut out, |row| {
        if c_api::accept_ui() != 0 { status::status(row) } else { 0 }
    });
    1
}

/// gate.gravidar_post_row(index): a row; nil past the end.
pub fn gravidar_post_row(lua: &mut Lua) -> i32 {
    let index = lua.number(1);
    STATE.lua_out.with_mut(|out| {
        let mut length = 0;
        if c_api::accept_ui() != 0
            && math::isfinite(index)
            && (0.0..INDEX_LIMIT).contains(&index)
            && float::floor(index) == index
        {
            let index = float::to_u64_c(index);
            let count = STATE.rows.load(Ordering::SeqCst);
            if (index as i64) < count {
                length = rows::row(&mut Row::begin(out), index, count);
            }
        }
        if length != 0 {
            lua.push_text(&out[..length as usize]);
        } else {
            lua.push_nil();
        }
    });
    1
}
