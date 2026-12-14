//! Every velocity request X4 makes (C's request_dispatch).
use x4::c::{Opaque, c_int};
use x4::{Address, image};

use super::c_api;

/// X4's call: to the pilot inputs with the call site's 9.00 RVA while they own the entry (read by
/// compare-and-swap), else to X4's own entry through the trampoline slot; their answer to X4.
pub extern "C" fn dispatch(object: Opaque, value: f64, axis: c_int, epsilon: f64, ret: Address) -> usize {
    let caller = image::rva900(ret.value().wrapping_sub(image::base() as usize));
    if c_api::entry_owned() {
        return c_api::pilot_request(object, value, axis, epsilon, caller);
    }
    c_api::x4_request(object, value, axis, epsilon)
}
