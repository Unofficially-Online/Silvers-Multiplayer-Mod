//! The stop, with the other pilot hooks (pilot_native): pilot_aim_present's part, the vtable entries back, the
//! handshakes cleared, the aim and its script off (paim_restore).
use x4::c::Opaque;

use super::c_api;
use super::entries_install::uninstall;
use super::state::STATE;

/// Everything of the aim back as before arming.
pub fn restore() {
    c_api::present_restore();
    uninstall();
    STATE.target_for.set(Opaque::NULL);
    STATE.target.set(Opaque::NULL);
    STATE.turn_for.set(Opaque::NULL);
    STATE.turn_target.set(Opaque::NULL);
    STATE.dot_for.set(Opaque::NULL);
    c_api::set_aim_armed(0);
    STATE.assist_on.set(0);
    c_api::set_script_fire(0);
    STATE.script_on.set(0);
}
