//! Which ship an Agent belongs to: fixture actor slot `index` still holds its ship (the same runtime ID),
//! whose movement controller is X4's NavigationController (or a stock slot's copy of its vtable) with this
//! Agent's state banks (agent_identity). Every read is guarded, as C's read_local.
use x4::data::{component, movement_controller, navigation_agent, navigation_controller, positional};
use x4::{Address, image};

use super::c_api;

/// A guarded read of the pointer at `at` (C's `read_local(at, &pointer, 8)`).
fn pointer_at(at: Address) -> Option<Address> {
    at.read::<usize>().map(Address::new)
}

/// The object's runtime ID, a guarded read (C's `read_local(object + 8, &id, 8)`).
fn runtime_id(object: Address) -> Option<u64> {
    object.offset(component::RUNTIME_ID.offset).read::<u64>()
}

/// The controller's vtable is X4's NavigationController's, or a stock slot's copy of it (that ship keeps its
/// Agent).
fn navigation_vtable(vtable: Address) -> bool {
    vtable == image::address(navigation_controller::global::VTABLE.rva)
        || c_api::vtable_is_copy(vtable.value()) != 0
}

/// Fixture actor slot `index` (0-based) is the ship whose Agent is `agent`.
pub fn identify(index: u32, agent: Address) -> bool {
    let object = c_api::actor_component(index);
    if object.is_null() || runtime_id(object) != Some(c_api::actor_id(index)) {
        return false;
    }
    let Some(controller) = pointer_at(object.offset(positional::MOVEMENT_CONTROLLER)) else {
        return false;
    };
    let Some(vtable) = pointer_at(controller) else {
        return false;
    };
    if !navigation_vtable(vtable) {
        return false;
    }
    pointer_at(controller.offset(movement_controller::proposed::STATE_BANKS))
        == Some(agent.offset(navigation_agent::STATE_BANKS))
}
