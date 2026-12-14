//! Arming (UI thread): own_predict presents, the pins hold; on a client with no presentation our UI move takes
//! X4's UI controller entry (pilot_present's pres_ui_move holds it otherwise).
use x4::data::ui_controller;
use x4::hook::Code;
use x4::{CText, gate, image};

use super::c_api;
use super::scope_apply::{UiMove, ui_move};
use super::state::STATE;

/// Arm once: 1 armed, 0 refused with the reason in `why` (C: ophud_arm).
pub fn arm() -> bool {
    if STATE.armed.is_set() {
        return true;
    }
    if !gate::on_frame_thread() {
        STATE.why.set(CText::of(c"thread"));
        return false;
    }
    if c_api::own_predict_armed() == 0 || c_api::own_predict_mode() != c_api::own_predict_present() {
        STATE.why.set(CText::of(c"own_predict_present"));
        return false;
    }
    if c_api::display_pins() == 0 || c_api::present_pins() == 0 {
        STATE.why.set(CText::of(c"pins"));
        return false;
    }
    if c_api::present_slot() == 0 {
        // No presentation here, so pres_ui_move never takes the UI entry: it is ours.
        let entry =
            image::address_in(c_api::pnat_base(), ui_controller::proposed::global::VBI_MOVE_ENTRY.rva);
        let x4_move = image::address(ui_controller::function::MOVE.rva);
        let ours = Code::of::<UiMove>(ui_move).address();
        if c_api::swap8(entry, x4_move, ours, 1) == 0 {
            STATE.why.set(CText::of(c"ui_entry"));
            return false;
        }
        STATE.ui_installed.set(true);
    }
    STATE.restored.set(false);
    STATE.armed.set(true);
    true
}
