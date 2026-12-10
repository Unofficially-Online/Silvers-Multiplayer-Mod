//! The pins: every function this module calls or mirrors hashes as pinned, and the station's vtable holds the
//! planned-sequence and owner functions (C's uicons_pins).
use x4::data::{component, container, object, station};
use x4::image;

use super::c_api;

/// True when every pin holds; otherwise the failing RVA goes to pin_failed_rva.
pub fn pins() -> bool {
    for index in 0..c_api::pin_count() {
        if c_api::pin_holds(index) == 0 {
            c_api::set_pin_failed(c_api::pin_rva(index));
            return false;
        }
    }
    let vtable = image::address(station::global::VTABLE.rva);
    let planned = vtable.offset(container::slot::PLANNED_SEQUENCE.offset()).load_plain::<usize>();
    if planned != image::address(container::proposed::function::PLANNED_SEQUENCE.rva).value() {
        c_api::set_pin_failed(station::global::VTABLE.rva);
        return false;
    }
    let owner = vtable.offset(component::slot::OWNER.offset()).load_plain::<usize>();
    if owner != image::address(object::proposed::pin::GET_TRUE_OWNER.rva).value() {
        c_api::set_pin_failed(station::global::VTABLE.rva);
        return false;
    }
    true
}
