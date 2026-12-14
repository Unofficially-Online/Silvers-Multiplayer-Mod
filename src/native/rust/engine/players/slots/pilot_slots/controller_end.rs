//! X4 ends a slot's PlayerController at a docking: a docking ship gets its docking controller and X4 deletes
//! the old one, for a slot's ship C_k in the middle of the simulation and outside every scope, so the
//! destructor's player side would hit slot 1's. The destructor's entry is hooked: for a seated slot's
//! controller it runs in that slot's scope, and the seat becomes 'docked' (no controller), which the next
//! pass confirms. Every other controller passes. The state and the site's install are C's
//! (hud_state.h: the status row, the hooks, head_own and the tests read them by name).
use core::ffi::c_void;

use x4::{Address, CText};

use super::{c_api, scope, scope_store};

/// X4's destructor (through the trampoline, or a test's own) with the ending controller and its thread noted
/// for its length (head_own drops its head), the outer ones back after (C's pslot_ctl_end_call).
fn end_call(original: Address, controller: *mut c_void) {
    let was = c_api::ending();
    let was_thread = c_api::ending_thread();
    c_api::ending_set(Address::new(controller.addr()));
    c_api::ending_thread_set(c_api::current_thread());
    c_api::ctl_end_original_call(original, controller);
    c_api::ending_set(was);
    c_api::ending_thread_set(was_thread);
}

/// The seat of a docked ship: no controller, to be checked by the next pass.
fn docked(k: u32) {
    c_api::slot_controller_clear(k);
    c_api::slot_docked_set(k);
}

/// The hooked destructor's entry (C's pslot_ctl_end): a seated slot's controller ends in its slot's scope
/// (already inside it: right there) and the seat becomes docked; any other, or our own release, passes.
pub fn ctl_end(controller: *mut c_void) {
    let test_original = c_api::ctl_end_original();
    let original = if test_original.is_null() {
        c_api::slot_page().offset(c_api::ctl_end_trampoline() as usize)
    } else {
        test_original
    };
    let k = scope_store::of(controller.cast_const());
    if k == 0 || c_api::slot_seated(k) == 0 || c_api::own_release() != 0 {
        end_call(original, controller);
        return;
    }
    // Already inside its scope: X4's docking reached from the slot's own Move (pilot_foot_body).
    if c_api::scope_slot() == k {
        end_call(original, controller);
        docked(k);
        c_api::ctl_ends_inside_add();
        return;
    }
    let scoped = scope::enter(k);
    end_call(original, controller);
    docked(k);
    if scoped {
        c_api::ctl_ends_scoped_add();
        if !scope::leave(k) {
            scope::async_fail(CText::of(c"ctl_end_leave"));
        }
    } else {
        c_api::ctl_ends_plain_add();
    }
}
