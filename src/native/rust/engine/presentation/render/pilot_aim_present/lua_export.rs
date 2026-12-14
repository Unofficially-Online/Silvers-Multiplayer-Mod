//! The Lua methods gate.pilot_aim_present(1|0) and gate.pilot_aim_present_status() (UI thread).
use x4::lua::Lua;

use super::c_api::{self, STATUS_BYTES};
use super::module_arm::arm;
use super::state::STATE;

/// gate.pilot_aim_present(1|0): this client's own guns presented at its latest aim, or not; 1|0 and why
/// (lua_pilot_aim_present).
pub fn pilot_aim_present(lua: &mut Lua) -> i32 {
    let ok = x4::c::is(c_api::accept_ui()) && arm(lua.number(1) == 1.0);
    lua.push_flag(ok);
    lua.push_text(STATE.why.get().bytes().expect("paimp_why"));
    2
}

/// gate.pilot_aim_present_status(): the status row (lua_pilot_aim_present_status).
pub fn pilot_aim_present_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let n = c_api::status_done(&mut out);
    lua.push_text(&out[..n]);
    1
}
