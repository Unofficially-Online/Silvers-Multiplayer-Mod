//! The Lua surface: gate.pilot_foot().
use x4::CText;
use x4::lua::Lua;

use super::c_api;
use super::foot_arm::arm;

/// gate.pilot_foot(): slot 1 gets up and walks through the stock record on every client; after gate.pilot_stock,
/// before the first tick, on every client; 1, or 0 and the reason.
pub fn pilot_foot(lua: &mut Lua) -> i32 {
    c_api::arm_refuse(CText::of(c"thread"));
    let ok = c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    lua.push_text(c_api::arm_why().bytes().expect("pstk_arm_why"));
    2
}
