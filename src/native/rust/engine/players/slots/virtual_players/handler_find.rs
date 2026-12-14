//! An InputMapping handler's kind from the kept handler table (by its 9.00 RVA; unknown outside the image).
use x4::data::image::rva::END;
use x4::{Address, image};

use super::c_api;
use super::types::{HANDLERS, handler};

/// The kind of the handler at `pointer` (vpl_handler_kind): handler::UNKNOWN below `base_at`, past the image's
/// end or not in the table.
pub fn kind(pointer: Address, base_at: Address) -> u32 {
    if pointer.value() < base_at.value() {
        return handler::UNKNOWN;
    }
    let rva = image::rva900(pointer.value().wrapping_sub(base_at.value()));
    if rva >= END as usize {
        return handler::UNKNOWN;
    }
    let rva = rva as u32;
    (0..HANDLERS).find(|&i| c_api::handler_rva(i) == rva).map_or(handler::UNKNOWN, c_api::handler_kind)
}
