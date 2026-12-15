//! The Lua methods gate.pilot_teleport(entry) and gate.pilot_teleport_frame().
use x4::CText;
use x4::lua::Lua;

use super::c_api;
use super::rows_write::{take_rows, with_taken};
use super::session_arm::arm;

/// gate.pilot_teleport(entry): arms the module (after gate.pilot_foot_slots and gate.pilot_foot_bodies, before the
/// first tick); entry 1: native_gate_teleport_room_entry, 0 the earlier path; 1, or 0 and the reason.
pub fn pilot_teleport(lua: &mut Lua) -> i32 {
    c_api::arm_refuse(CText::of(c"thread"));
    let entry = lua.number(1);
    let ok = c_api::accept_ui() != 0 && (entry == 0.0 || entry == 1.0) && arm(entry == 1.0);
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    lua.push_text(c_api::arm_why().bytes().unwrap_or_default());
    2
}

/// gate.pilot_teleport_frame(): the PILOT_TELEPORT rows since the last call, nil if none.
pub fn pilot_teleport_frame(lua: &mut Lua) -> i32 {
    if c_api::accept_ui() != 0 && take_rows() {
        with_taken(|text| lua.push_text(text));
    } else {
        lua.push_nil();
    }
    1
}
