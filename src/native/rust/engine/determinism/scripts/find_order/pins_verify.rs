//! The pins checked before either call site is moved: the component finds' Execute with its call site; the range
//! finds' Execute, their store and the store's in-order walk, whole (the node layout and the walk are what the
//! sort relies on).
use x4::data::{find_component_action, find_space_in_range_action};
use x4::require::pin_ok;

/// FindComponentAction::Execute, whole, with the call site (the store's entry may carry another observer). C's
/// find_order_pinned.
pub fn verify_component() -> bool {
    pin_ok(&find_component_action::function::EXECUTE)
}

/// The range finds' Execute, store and in-order walk, whole, in that order. C's find_order_space_pinned.
pub fn verify_space() -> bool {
    pin_ok(&find_space_in_range_action::proposed::pin::EXECUTE_WHOLE)
        && pin_ok(&find_space_in_range_action::proposed::pin::STORE_RESULT_WHOLE)
        && pin_ok(&find_space_in_range_action::proposed::pin::STORE_TREE_COMPONENTS_WHOLE)
}
