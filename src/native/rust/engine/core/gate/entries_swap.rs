//! The step trace's vtable entries (C's st_slot_swap, st_hw_swap, st_sg_swap in core/gate.c): each swapped by
//! ONE compare-and-swap with its protection raised and put back (x4::patch::swap_entry), whether it held
//! `expected`. The entries are generated facts: LinearFlightControlModel's step slot and SetTarget slot, the
//! Highway's point map slot.
use x4::data::{highway, linear_flight_control_model};
use x4::{Address, image, patch};

/// C's st_slot_swap: slot 14 of LinearFlightControlModel's vtable (the step).
pub fn slot_swap(expected: Address, value: Address) -> bool {
    let entry = linear_flight_control_model::proposed::site::VTABLE_STEP_ENTRY.rva;
    patch::swap_entry(image::address(entry), expected, value)
}

/// C's st_hw_swap: the Highway's point map entry.
pub fn hw_swap(expected: Address, value: Address) -> bool {
    let entry = highway::proposed::site::VTABLE_POINT_MAP_ENTRY.rva;
    patch::swap_entry(image::address(entry), expected, value)
}

/// C's st_sg_swap: LinearFlightControlModel's SetTarget entry.
pub fn sg_swap(expected: Address, value: Address) -> bool {
    let entry = linear_flight_control_model::proposed::site::VTABLE_SET_TARGET_ENTRY.rva;
    patch::swap_entry(image::address(entry), expected, value)
}
