//! What the C unit sees of the dock controller state while C code still reads it (tools/dev/rust_shell.py).
use core::ffi::{c_char, c_int};

use x4::Address;
use x4::c::{Opaque, flag, slice_mut};

use super::{controller_read, pins_verify};

/// The census text's buffer size in C (`char out[512]`; every caller passes a 512-byte array).
const TEXT_BYTES: usize = 512;

/// The caller's text buffer, or None for C's NULL (C faults on it only when it writes the text).
fn text_buffer<'a>(out: *mut c_char) -> Option<&'a mut [u8]> {
    if out.is_null() { None } else { Some(slice_mut(out.cast::<u8>(), TEXT_BYTES)) }
}

x4::c_api! {
    module "determinism/flight/dock" prefix x4dock;
    functions {
        fn dock_state_pins() -> c_int = flag(pins_verify::pins_verify());
        fn dock_controller_state(controller: Address, object: Opaque, out: *mut c_char) -> c_int =
            flag(controller_read::controller_state(
                controller,
                Address::new(object.value()),
                text_buffer(out),
            ));
    }
}
