//! The Lua method gate.pilot_present_hud_zone(on): arms the module (UI thread).
use x4::c::{flag, is};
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
            c_api::rooms_reset();
            c_api::rooms_enable(flag(on == 1.0 && is(c_api::rooms_pins())));
        }
    }
    if ok {
        STATE.asked.set_raw(to_i32_c(on));
        let enabled = guest_hud(to_i32_c(on), c_api::stats_slot());
        STATE.on.set(enabled);
        if !enabled {
            c_api::rooms_enable(0);
        }
    }
    lua.push_flag(ok);
    1
}

/// Player one keeps the stock scanners on both first arm and an identical UI reload.
fn guest_hud(requested: i32, slot: u32) -> bool {
    requested != 0 && slot >= 2
}

#[cfg(test)]
mod tests {
    use super::guest_hud;

    /// The room pass follows the HUD switch and runs only on a guest.
    #[test]
    fn rooms_require_an_enabled_guest() {
        assert!(!guest_hud(1, 0));
        assert!(!guest_hud(1, 1));
        assert!(!guest_hud(0, 2));
        assert!(guest_hud(1, 2));
        assert!(guest_hud(1, 8));
    }
}
