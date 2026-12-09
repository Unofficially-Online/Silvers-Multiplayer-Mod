//! gate.pilot_fresh(1|0): the probe turns the fresh read off when the switch is false.
use x4::lua::Lua;

use super::c_api::accept_ui;
use super::state::STATE;

/// gate.pilot_fresh(on): set the switch; 1 when accepted (UI thread, on is 0 or 1).
pub fn pilot_fresh(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let ok = accept_ui() && (on == 0.0 || on == 1.0);
    if ok {
        STATE.on.set(on == 1.0);
    }
    lua.push_number(if ok { 1.0 } else { 0.0 });
    1
}
