//! The UI part of a pass: VBI slot 6 (the UI controller's handler) run as a step runs it, with uif_extra set.
use core::sync::atomic::Ordering::SeqCst;

use x4::guard;
use x4::{Address, image};

use super::c_api;
use super::cameras_find::vtable_rva;
use super::state::STATE;
use crate::presentation::ui::replay::ui_replay::ui_scope;
use x4::data;

/// VBI slot 6's object: the table's entry (the saved one while a render-only frame masks it), when it has the UI
/// controller's VBI handler vtable; NULL otherwise (uif_ui_object).
pub fn ui_object() -> Address {
    if !c_api::image_mapped() {
        return Address::NULL;
    }
    let Some(table) = c_api::sample_word(image::address(data::vbi_table::global::INSTANCE.rva)) else {
        return Address::NULL;
    };
    let table = Address::new(table as usize);
    if table.is_null() {
        return Address::NULL;
    }
    let slot = data::vbi_table::proposed::SLOT_UI;
    let object = if c_api::render_masked() != 0
        && c_api::render_table() == table
        && !c_api::render_saved(slot).is_null()
    {
        c_api::render_saved(slot)
    } else {
        match c_api::sample_word(table.offset(8 * slot as usize)) {
            Some(object) => Address::new(object as usize),
            None => return Address::NULL,
        }
    };
    if !object.is_null() && vtable_rva(object) == data::ui_controller::global::VBI_HANDLER_VTABLE.rva {
        object
    } else {
        Address::NULL
    }
}

/// Runs `object`'s VBI Move once with uif_extra set, timed (uif_ui_pass); a missing Move counts a UI skip.
pub fn ui_pass(object: Address) {
    let vtable = object.load_plain::<Address>();
    let entry =
        c_api::sample_word(vtable.offset(data::ui_controller::proposed::slot::VBI_HANDLER_MOVE.offset()));
    let Some(run) = entry.and_then(c_api::vbi_move_of) else {
        STATE.skip_ui.set(STATE.skip_ui.get().wrapping_add(1));
        return;
    };
    let t0 = c_api::qpc();
    STATE.extra.swap(1, SeqCst);
    let scope = ui_scope::enter(true);
    guard::finally(
        || c_api::vbi_move_run(run, object),
        || {
            ui_scope::leave(scope);
            STATE.extra.swap(0, SeqCst);
        },
    );
    let us = c_api::us_of(c_api::qpc().wrapping_sub(t0));
    STATE.ui_calls.set(STATE.ui_calls.get().wrapping_add(1));
    STATE.win_ui.set(STATE.win_ui.get().wrapping_add(1));
    STATE.ui_us_sum.set(STATE.ui_us_sum.get().wrapping_add(us));
    if us > STATE.ui_us_max.get() {
        STATE.ui_us_max.set(us);
    }
    let estimate = STATE.ui_est_us.get();
    STATE.ui_est_us.set(if estimate != 0 { estimate.wrapping_mul(7).wrapping_add(us) / 8 } else { us });
}
