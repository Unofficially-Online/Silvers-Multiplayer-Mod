//! The session's end (with the pilot pieces): X4's UI entry back; a scope still open is closed first.
use x4::data::ui_controller;
use x4::hook::Code;
use x4::{gate, image};

use super::c_api;
use super::scope_apply::{UiMove, ui_move};
use super::scope_restore::leave;
use super::state::STATE;

/// Put X4's UI move back when ours holds the entry; `restored` says whether it did (C: ophud_restore).
pub fn restore() {
    if !STATE.armed.is_set() {
        return;
    }
    if gate::on_frame_thread() {
        leave();
    }
    if STATE.ui_installed.is_set() {
        let entry =
            image::address_in(c_api::pnat_base(), ui_controller::proposed::global::VBI_MOVE_ENTRY.rva);
        let ours = Code::of::<UiMove>(ui_move).address();
        let x4_move = image::address(ui_controller::function::MOVE.rva);
        if c_api::swap8(entry, ours, x4_move, 1) != 0 {
            STATE.ui_installed.set(false);
        }
    }
    STATE.restored.set(!STATE.ui_installed.is_set());
    STATE.armed.set(false);
}
