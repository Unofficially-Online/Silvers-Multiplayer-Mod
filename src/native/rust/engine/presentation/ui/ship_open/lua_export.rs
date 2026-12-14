//! gate.ship_sound_open(on), from the probe on the UI thread.
use x4::lua::Lua;

use super::c_api;
use super::entries_install::install;
use super::state::STATE;

/// gate.ship_sound_open(on): installs at once with on; 1 = set (on: the pins hold and the six entries are X4's).
pub fn ship_sound_open(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let mut ok = c_api::accept_ui() != 0 && (on == 0.0 || on == 1.0);
    if ok && STATE.installed.get() != 0 {
        ok = on == 1.0; // an identical rerun after a UI reload
    } else if ok && on == 1.0 {
        ok = c_api::pins_hold() && install();
    }
    if ok {
        STATE.on.set(i32::from(on == 1.0));
    }
    lua.push_flag(ok);
    1
}
