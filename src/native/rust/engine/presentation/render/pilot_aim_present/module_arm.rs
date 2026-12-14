//! Arming: the pins, X4's functions, the value slot made ours and the dot's call; the stop takes both back.
use x4::CText;
use x4::c::is;
use x4::data::{component, ik_value, weapon};
use x4::image;

use super::c_api::{self, Functions};
use super::pins_verify::{pins, value_slot};
use super::state::STATE;

/// Takes the dot's call and the value slot back where they are ours (paimp_uninstall).
fn uninstall() {
    if is(c_api::dot_installed()) {
        let _ = c_api::dot_site(false);
    }
    if STATE.installed.is_set() && c_api::swap_value_slot(value_slot(), false) {
        STATE.installed.set(false);
    }
}

/// gate.pilot_aim_present's arming: on arms once (UI thread, after pilot_aim, pins held); off takes back. The
/// answer is whether it is set; `why` says how (paimp_arm).
pub fn arm(on: bool) -> bool {
    if !on {
        uninstall();
        STATE.armed.set(false);
        STATE.active.set(false);
        STATE.why.set(CText::of(c"off"));
        return true;
    }
    if STATE.armed.is_set() {
        return true;
    }
    if x4::os::thread_id() != c_api::ui_thread() {
        STATE.why.set(CText::of(c"thread"));
        return false;
    }
    if c_api::paim_armed() == 0 {
        STATE.why.set(CText::of(c"pilot_aim"));
        return false;
    }
    if !pins() {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    STATE.value_original.set(c_api::image_value_original(image::address(ik_value::proposed::rva::GET_THUNK)));
    let mut functions = STATE.functions.get();
    functions.muzzle = Functions::image_muzzle(&weapon::function::GET_LAUNCH_TRANSFORM);
    functions.lead = Functions::image_lead(&weapon::proposed::function::LEAD_ON_TARGET);
    STATE.functions.set(functions);
    if !c_api::swap_value_slot(value_slot(), true) {
        STATE.why.set(CText::of(c"value_slot"));
        return false;
    }
    STATE.installed.set(true);
    let mut sample = STATE.sample.get();
    sample.valid = 0;
    STATE.sample.set(sample);
    STATE.armed.set(true);
    STATE.why.set(CText::of(c"armed"));
    let mut functions = STATE.functions.get();
    functions.place = Functions::image_place(&weapon::proposed::function::AIM_DOT_PLACE);
    functions.gtr = Functions::image_gtr(&component::function::TRANSFORM_RELATIVE_TO);
    STATE.functions.set(functions);
    // without it (no near page, or X4's call changed) the dots stay at the simulated ship
    if !c_api::gtr_pin_holds() || !c_api::dot_site(true) {
        STATE.why.set(CText::of(c"armed_no_dots"));
    }
    true
}

/// pilot_aim's stop: both back, unarmed, the table down, the sample forgotten (paimp_restore).
pub fn restore() {
    uninstall();
    STATE.armed.set(false);
    STATE.active.set(false);
    STATE.gun_count.set(0);
    let mut sample = STATE.sample.get();
    sample.valid = 0;
    STATE.sample.set(sample);
}
