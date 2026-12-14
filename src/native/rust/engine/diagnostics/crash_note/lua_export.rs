//! The Lua method gate.crash_note (C's diagnostics/lua/crash_note_lua.h).
use x4::lua::Lua;

use super::{c_api, note_arm};

/// gate.crash_note(note path, debug log path or nil): arms the note and the player-gone guard; pushes 1 or 0.
pub fn crash_note(lua: &mut Lua) -> i32 {
    let note = lua.text_c(1);
    let log = lua.text_c(2);
    let armed = note_arm::arm(note, log);
    if armed != 0 {
        c_api::pgone_install();
    }
    lua.push_number(f64::from(armed));
    1
}
