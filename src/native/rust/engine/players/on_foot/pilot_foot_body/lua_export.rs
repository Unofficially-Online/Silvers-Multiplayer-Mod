//! The Lua surface: gate.pilot_foot_bodies().
use x4::lua::Lua;

use super::bodies_arm::arm;
use super::c_api;

/// gate.pilot_foot_bodies(): slots 2..N's players into their seats' rooms on every client, after gate.pilot_foot
/// and the stock slots, before the first tick; 1, or 0 and the reason.
pub fn pilot_foot_bodies(lua: &mut Lua) -> i32 {
    c_api::arm_refuse(x4::CText::of(c"thread"));
    let ok = c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    lua.push_text(c_api::arm_why().bytes().expect("pstk_arm_why"));
    2
}
