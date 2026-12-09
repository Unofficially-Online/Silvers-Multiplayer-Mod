//! The Lua methods gate.escort_present, gate.escort_present_set and gate.escort_present_status (UI thread).
use x4::lua::Lua;

use super::c_api;
use super::escorts_set::set;
use super::hooks_install::arm;
use super::state::STATE;
use super::types::MAX_ESCORTS;

/// The longest set text taken: MAX_ESCORTS IDs of up to 20 digits and their commas.
const SET_TEXT_BYTES: usize = MAX_ESCORTS * 21;

/// gate.escort_present(1): the probe arms the two colour hooks; 1 armed (lua_escort_present).
pub fn escort_present(lua: &mut Lua) -> i32 {
    let ok = lua.number(1) == 1.0 && c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    1
}

/// gate.escort_present_set('id,id,...'): this client's escorts as decimal runtime IDs, '' clears; 1 taken
/// (lua_escort_present_set).
pub fn escort_present_set(lua: &mut Lua) -> i32 {
    let text = lua.text(1);
    let mut ids = [0u64; MAX_ESCORTS];
    let mut n = 0usize;
    let mut ok = c_api::accept_ui() != 0
        && STATE.armed.is_set()
        && text.is_some_and(|text| text.len() < SET_TEXT_BYTES);
    let text = text.unwrap_or_default();
    // Lua's string ends in a NUL past its length: index `len` reads as 0, as C's `*text`.
    let byte_at = |at: usize| text.get(at).copied().unwrap_or(0);
    let mut at = 0usize;
    while ok && byte_at(at) != 0 {
        let (value, end) = c_api::decimal_at(text, at);
        if end == at || n >= MAX_ESCORTS || value == 0 {
            ok = false;
            break;
        }
        ids[n] = value;
        n += 1;
        at = end;
        if byte_at(at) == b',' {
            at += 1;
        } else if byte_at(at) != 0 {
            ok = false;
        }
    }
    lua.push_flag(ok && set(&ids[..n]));
    1
}

/// gate.escort_present_status(): the ESCORT_PRESENT row, as srow_done keeps it (lua_escort_present_status).
pub fn escort_present_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 160];
    let n = c_api::status_done(&mut out);
    lua.push_text(&out[..n]);
    1
}
