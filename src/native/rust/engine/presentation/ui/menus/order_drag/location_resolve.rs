//! The hooked order location function: X4's own answer, then, for the dragged order, the component and place
//! under this player's mouse (odrag_location).
use x4::{Address, Ordering, data};

use super::c_api;
use super::state::STATE;

/// The component of a runtime ID: the test's, else the UI replay's lookup (odrag_component).
pub fn component(id: u64) -> Address {
    match STATE.component_test.get() {
        Some(test) => c_api::component_by_test(test, id),
        None => c_api::component_of(id),
    }
}

/// `component` is of the ship class GetOrderLocationData tests (odrag_is_ship): its vtable read guarded, then
/// X4's class test (slot 572) with that class.
pub fn is_ship(component: Address) -> bool {
    if let Some(test) = STATE.ship_test.get() {
        return c_api::ship_by_test(test, component) != 0;
    }
    match component.read::<Address>() {
        Some(vtable) if !vtable.is_null() => c_api::ship_class_test(vtable, component) != 0,
        _ => false,
    }
}

/// X4's answer for `order` (component list in `components`, place in `position`), with the dragged order's
/// component and place in it (odrag_location).
pub fn location(call: &c_api::LocationCall) -> u8 {
    let mine = STATE.order.load(Ordering::SeqCst);
    let mut id = 0u64;
    // the order is read before the call: what X4 leaves of its value is X4's
    if mine != 0
        && !call.order.is_null()
        && call.order.load_plain::<u32>() == data::value::proposed::SCRIPT_VALUE_TYPE_ORDER
    {
        id = call.order.offset(8).load_plain::<u64>();
    }
    let answer = c_api::call_original(call);
    if answer == 0 || id == 0 || id != mine || call.components.is_null() {
        return answer;
    }
    let first = call.components.load_plain::<Address>();
    if first == call.components.offset(8).load_plain::<Address>() {
        return answer;
    }
    let at = component(STATE.at.load(Ordering::SeqCst));
    if at.is_null() {
        return answer;
    }
    first.store_plain(at);
    let place = STATE.place.get();
    for (i, value) in place.into_iter().enumerate() {
        call.position.offset(4 * i).store_plain(value);
    }
    STATE.drawn.fetch_add(1, Ordering::SeqCst);
    answer
}
