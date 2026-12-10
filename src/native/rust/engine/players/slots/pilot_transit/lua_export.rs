//! The Lua method gate.pilot_present_transit(on) (UI thread): arms the cockpit gate effect for players 2..N; 1 =
//! on, which checks X4's code on slot 2..N; an identical rerun after a UI reload succeeds.
use x4::lua::Lua;

use super::c_api;
use super::state;

/// gate.pilot_present_transit(on): 1 accepted (lua_pilot_present_transit).
pub fn pilot_present_transit(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let mut ok = c_api::accept_ui() != 0 && (on == 0.0 || on == 1.0);
    // `on` is 0 or 1 wherever it is used as C's (int)on below
    let on_int = i32::from(on == 1.0);
    if ok && c_api::present_armed() != 0 {
        ok = c_api::asked() == on_int; // an identical rerun after a UI reload
    } else if ok {
        if on == 1.0 && c_api::stats_slot() >= 2 {
            ok = c_api::pins() != 0;
        }
        if ok {
            state::reset(); // the first arming: counters from 0
        }
    }
    if ok {
        c_api::set_asked(on_int);
        c_api::set_on(i32::from(on_int != 0 && c_api::stats_slot() >= 2));
    }
    lua.push_flag(ok);
    1
}
