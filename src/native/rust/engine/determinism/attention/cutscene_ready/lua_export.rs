//! The Lua methods gate.cutscene_ready, gate.cutscene_ready_status, gate.cutscene_ready_row
//! (C's lua/cutscene_ready_lua.h).
use x4::CText;
use x4::lua::Lua;

use super::state::STATE;
use super::{c_api, module_arm, rows_log, status_write};

/// Bytes of the status buffer (C's char out[256]).
const STATUS_BYTES: usize = 256;

/// gate.cutscene_ready(): arm before the first tick, with serial pathing (C's lua_cutscene_ready).
pub fn cutscene_ready(lua: &mut Lua) -> i32 {
    lua.push_flag(c_api::accept_ui() != 0 && module_arm::module_arm());
    1
}

/// gate.cutscene_ready_status(): its row, or its stage (C's lua_cutscene_ready_status).
pub fn cutscene_ready_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let answer = if c_api::accept_ui() != 0 {
        let mut row = x4::Row::begin(&mut out);
        status_write::status_write(&mut row)
    } else {
        0
    };
    let n = c_api::status_done(CText::of(c"cutscene_ready_status"), &mut out, answer);
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_text(STATE.stage.get().bytes().expect("cr_stage"));
    }
    1
}

/// gate.cutscene_ready_row(): the next posted cutscene, nil when none (C's lua_cutscene_ready_row).
pub fn cutscene_ready_row(lua: &mut Lua) -> i32 {
    let taken = if c_api::accept_ui() != 0 { rows_log::row_take() } else { None };
    match taken {
        Some(index) => {
            let (row, end) = rows_log::row_text(index);
            lua.push_text(&row[..end]);
        }
        None => lua.push_nil(),
    }
    1
}
