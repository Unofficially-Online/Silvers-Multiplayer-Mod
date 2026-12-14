//! The wrapper X4's two UI hold calls reach: on, a hold of the UI reaches nothing and a release gives back only a
//! hold X4 took natively; off, X4's own, remembered so it is given back as taken.
use x4::c::Opaque;
use x4::{Component, Ordering};

use super::c_api;
use super::holds_count::{count_given_back, count_taken};
use super::state::{STATE, bump};

/// X4's hold function, 0 when none is set.
fn native(component: Option<Component>, on: u8) -> u64 {
    match STATE.native_keep.get() {
        Some(keep) => keep(c_api::opaque_of(component), on),
        None => 0,
    }
}

/// The UI's hold (`on` nonzero) or release of `component`: X4's answer, or 0 when kept here (uih_keep).
pub fn filter_keep(component: Option<Component>, on: u8) -> u64 {
    if STATE.on.load(Ordering::SeqCst) == 0 {
        // Off: X4's own, and remembered so it is given back as taken.
        if on != 0 {
            count_taken(component, 1);
            bump(&STATE.passed_adds);
        } else {
            let _ = count_given_back(component);
            bump(&STATE.passed_drops);
        }
        return native(component, on);
    }
    if on != 0 {
        bump(&STATE.adds);
        return 0;
    }
    if count_given_back(component) {
        bump(&STATE.passed_drops);
        return native(component, 0);
    }
    bump(&STATE.drops);
    0
}

/// The add site's target (uih_keep_add): X4's UI hold call, on X4's UI thread.
pub extern "C" fn keep_add(component: Opaque, on: u8) -> u64 {
    filter_keep(c_api::component_of(component), on)
}

/// The drop site's target (uih_keep_drop): X4's UI release call, on X4's UI thread.
pub extern "C" fn keep_drop(component: Opaque, on: u8) -> u64 {
    filter_keep(c_api::component_of(component), on)
}
