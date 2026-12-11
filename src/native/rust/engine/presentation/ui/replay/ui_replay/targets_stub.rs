//! The soft target's two blocks (set and clear): X4's function at once, an event of this client's slot with the
//! cycling hint, or nothing (C's ui_replay/target.h).
use x4::data::{component, ui, ui_target_element};
use x4::{Address, Ordering, image};

use super::routes_walk::target_route;
use super::state::STATE;
use super::types::{OFFSET, REF, Route, op, site};
use super::{c_api, events_push, refs_encode};

/// A component's runtime ID (0 for none or unreadable; C's uirep_component_id).
pub fn component_id(component_at: Address) -> u64 {
    if component_at.is_null() {
        return 0;
    }
    component_at.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0)
}

/// Set the target actions' cycling hint (UI only; C's uirep_set_hint).
pub fn set_hint(id: u64) {
    image::store_value_in(c_api::pnat_base(), &ui::global::LAST_TARGET_HINT, id);
}

/// The target actions' cycling hint (C's uirep_get_hint).
pub fn get_hint() -> u64 {
    image::load_value_in(c_api::pnat_base(), &ui::global::LAST_TARGET_HINT)
}

/// The set block's call: the element's flag and offset, then its route (C's uirep_target_set_stub).
pub fn target_set_stub(component_at: Address, element: Address) {
    let flag = element.offset(ui_target_element::proposed::FLAG).read::<u8>().unwrap_or(0);
    let mut offset = [0u8; OFFSET];
    element.offset(ui_target_element::proposed::OFFSET).read_into(&mut offset);
    let route = target_route(site::TARGET_SET);
    if route == Route::Stock {
        STATE.target_passed.fetch_add(1, Ordering::SeqCst);
        c_api::x4_target_set(component_at.offset(component::UI_ASSOCIATION), &offset, flag);
        return;
    }
    if route == Route::Refuse {
        return;
    }
    let id = component_id(component_at);
    let mut data = [0u8; REF + 1 + OFFSET];
    refs_encode::put_ref((&mut data[..REF]).try_into().expect("reference"), id);
    data[REF] = flag;
    data[REF + 1..].copy_from_slice(&offset);
    if events_push::push(op::TARGET_SET, &data) {
        set_hint(id);
    }
}

/// The clear block's call by its route (C's uirep_target_clear_stub).
pub fn target_clear_stub(component_at: Address) {
    let route = target_route(site::TARGET_CLEAR);
    if route == Route::Stock {
        STATE.target_passed.fetch_add(1, Ordering::SeqCst);
        c_api::x4_target_clear(component_at.offset(component::UI_ASSOCIATION));
        return;
    }
    if route == Route::Refuse {
        return;
    }
    let mut data = [0u8; REF];
    refs_encode::put_ref(&mut data, component_id(component_at));
    if events_push::push(op::TARGET_CLEAR, &data) {
        set_hint(0);
    }
}
