//! The Lua methods gate.hud_boxes and gate.hud_boxes_status (UI thread).
use x4::lua::Lua;

use super::boxes_arm::arm;
use super::c_api;
use super::types::CHUNK_BYTES;

/// gate.hud_boxes(1, chunk): after gate.player_colours (its getElapsedTime hook); 1, or 0 and why (lua_hud_boxes).
pub fn hud_boxes(lua: &mut Lua) -> i32 {
    let chunk = lua.text(2).filter(|chunk| !chunk.is_empty() && chunk.len() < CHUNK_BYTES);
    let (ok, why) = if lua.number(1) == 1.0 && c_api::accept_ui() != 0 {
        arm(chunk)
    } else {
        (false, x4::CText::of(c"ui"))
    };
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    lua.push_text(why.bytes().unwrap_or(&[]));
    2
}

/// gate.hud_boxes_status(): the HUD_BOXES row, as srow_done keeps it (lua_hud_boxes_status).
pub fn hud_boxes_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; c_api::STATUS_BYTES];
    let n = c_api::status_done(&mut out);
    lua.push_text(&out[..n]);
    1
}
