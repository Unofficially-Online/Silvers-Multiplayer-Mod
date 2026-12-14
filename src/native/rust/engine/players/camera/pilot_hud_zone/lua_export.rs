//! The Lua method gate.pilot_present_hud_zone(on): arms the module (UI thread).
use x4::c::is;
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::state::STATE;
use super::{c_api, pins_verify, reset};

/// gate.pilot_present_hud_zone(on): 1 when set; the first arming checks the pins and installs (or takes back) the
/// event handlers, then zeroes the counters; an identical rerun answers the same (lua_pilot_present_hud_zone).
pub fn pilot_present_hud_zone(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let mut ok = is(c_api::accept_ui()) && (on == 0.0 || on == 1.0);
    if ok && is(c_api::pres_armed()) {
        ok = STATE.asked.raw() == to_i32_c(on); // an identical rerun after a UI reload
    } else if ok {
        // the first arming: counters from 0
        if on == 1.0 {
            ok = pins_verify::pins() && is(c_api::events_install());
        } else {
            c_api::events_uninstall();
        }
        if ok {
            reset();
        }
    }
    if ok {
        STATE.asked.set_raw(to_i32_c(on));
        STATE.on.set(to_i32_c(on) != 0 && c_api::stats_slot() >= 2);
    }
    lua.push_flag(ok);
    1
}
