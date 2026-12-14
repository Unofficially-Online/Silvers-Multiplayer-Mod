//! The Lua method gate.pilot_helm().
use x4::CText;
use x4::lua::Lua;

use super::c_api;
use super::helm_arm::arm;

/// gate.pilot_helm(): arms the module (after gate.pilot_foot_slots, before the first tick); 1, or 0 and the reason.
pub fn pilot_helm(lua: &mut Lua) -> i32 {
    c_api::arm_refuse(CText::of(c"thread"));
    let ok = c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    lua.push_text(c_api::arm_why().bytes().unwrap_or_default());
    2
}
