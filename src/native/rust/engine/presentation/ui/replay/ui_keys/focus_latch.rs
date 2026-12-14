//! The cursor mode after the window comes back to the front.
use core::sync::atomic::Ordering::SeqCst;

use x4::Address;

use super::c_api;
use super::state::STATE;

/// Notes where the window is at this poll; the first poll in front again runs X4's own cursor-mode refresh.
pub fn note(front: bool) {
    // X4 sets its cursor mode at input context changes only, so a change made while behind left the mouse dead.
    if front && STATE.focus_was.get() == 0 {
        if let Some(refresh) = STATE.focus_reset_test.get() {
            refresh();
            STATE.focus_refreshes.fetch_add(1, SeqCst);
        } else if let Some(input) = input_object() {
            c_api::steer_reset(input);
            STATE.focus_refreshes.fetch_add(1, SeqCst);
        }
    }
    STATE.focus_was.set(i32::from(front));
}

/// X4's input object, when the pilot module has bound its image and X4 has made the object and its refresh.
fn input_object() -> Option<Address> {
    if c_api::pnat_base() == Address::NULL || c_api::steer_reset_ready() == 0 {
        return None;
    }
    let global = x4::image::address_in(c_api::pnat_base(), x4::data::input::global::MANAGER.rva);
    global.read::<Address>().filter(|input| *input != Address::NULL)
}
