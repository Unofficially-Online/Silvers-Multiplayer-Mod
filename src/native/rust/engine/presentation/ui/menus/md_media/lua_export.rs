//! Lua: gate.md_media(1), gate.md_media_frame() (md_fullscreen's upkeep runs there too), gate.md_media_answer(seq),
//! gate.md_media_question(), gate.md_media_status() (the probe, the replay core, the bots; frame thread).
use x4::Row;
use x4::lua::Lua;
use x4::{float, math};

use super::answer_apply::answer;
use super::c_api;
use super::frame_apply::frame;
use super::questions_find::question;
use super::session_arm::arm;
use super::status_write::status;

/// gate.md_media(1): 1 armed (C: lua_md_media).
pub fn md_media(lua: &mut Lua) -> i32 {
    let armed = lua.number(1) == 1.0 && Lua::has_userdata() && c_api::accept_ui() && arm();
    lua.push_flag(armed);
    1
}

/// gate.md_media_frame(): the pictures the table holds (C: lua_md_media_frame).
pub fn md_media_frame(lua: &mut Lua) -> i32 {
    let mut n = 0;
    if c_api::accept_ui() {
        n = frame();
        let _ = c_api::fullscreen_frame(); // md_fullscreen installs and keeps its table here too
    }
    lua.push_number(f64::from(n));
    1
}

/// gate.md_media_answer(seq): 1 raised, 0 gone (C: lua_md_media_answer).
pub fn md_media_answer(lua: &mut Lua) -> i32 {
    let seq = lua.number(1);
    let raised = if c_api::accept_ui() && (1.0..=4_294_967_295.0).contains(&seq) && math::floor(seq) == seq {
        answer(float::to_u32_c(seq))
    } else {
        0
    };
    lua.push_number(f64::from(raised));
    1
}

/// gate.md_media_question(): the interaction ID of the newest live question here, 0 none (C:
/// lua_md_media_question).
pub fn md_media_question(lua: &mut Lua) -> i32 {
    let id = if c_api::accept_ui() { question() } else { 0 };
    lua.push_number(f64::from(id));
    1
}

/// gate.md_media_status(): the MD_MEDIA_STATUS row; an empty text when srow_done answers 0 or less, as C (C:
/// lua_md_media_status).
pub fn md_media_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 1600];
    out[0] = 0;
    let answer = {
        let mut row = Row::begin(&mut out);
        status(&mut row);
        row.end()
    };
    let n = c_api::status_done(&mut out, answer);
    lua.push_text(&out[..usize::try_from(n).unwrap_or(0)]);
    1
}
