//! Shared C counters and arrays. Only the two function-local statics are private to Rust.
use core::ffi::CStr;

use x4::c::{CVar, refer};
use x4::{CText, Cell};

use super::c_api as c;
use super::types::SECTORS;

/// Scan marks persist across publishes. Each callback determines which elements are valid.
pub static MARKS: Cell<[u8; SECTORS]> = Cell::new([0; SECTORS]);
/// Performance counter frequency, retried while zero.
pub static FREQUENCY: Cell<i64> = Cell::new(0);

/// Access the original array in place without moving it to the stack.
pub fn table<T: Copy, const N: usize>(var: &'static CVar<[T; N]>) -> &'static Cell<[T; N]> {
    refer(var.as_ptr().cast::<Cell<[T; N]>>()).expect("Gravidar wide table")
}

/// All wide counters use unsigned arithmetic.
pub fn add(counter: &CVar<u64>, delta: u64) {
    counter.set(counter.get().wrapping_add(delta));
}

/// Record a refusal whose caller is responsible for counting it.
pub fn refuse(reason: &'static CStr) -> bool {
    c::set_stage(CText::of(reason));
    false
}

/// Publish the reason before incrementing the interlocked failure counter.
pub fn fail(reason: CText) {
    c::set_stage(reason);
    c::failure();
}
