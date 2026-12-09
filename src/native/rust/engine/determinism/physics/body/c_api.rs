//! What the C unit sees of the body diagnostic while C code still calls it (tools/dev/rust_shell.py).
use core::ffi::{c_char, c_int, c_uint};

use x4::Address;
use x4::c::{flag, slice_mut};

use super::{body_read, lua_export};

/// The text buffer's size in C (`char out[1024]`; the Lua method and the tests pass 1024 bytes).
const TEXT_BYTES: usize = 1024;

/// The caller's text buffer, or None for C's NULL (C faults on it only when it writes the text).
fn text_buffer<'a>(out: *mut c_char) -> Option<&'a mut [u8]> {
    if out.is_null() { None } else { Some(slice_mut(out.cast::<u8>(), TEXT_BYTES)) }
}

/// A pointer at `at` into `value` by the probe's guarded sample read (core/gate.c); false when unreadable.
pub fn sample_address(at: Address, value: &mut Address) -> bool {
    sample_read_address(at, value) != 0
}

/// Eight bytes at `at` into `value` by the guarded sample read; false when unreadable (value may be partly
/// written, as C's).
pub fn sample_u64(at: Address, value: &mut u64) -> bool {
    sample_read_u64(at, value) != 0
}

/// Four bytes at `at` into `value` by the guarded sample read; false when unreadable.
pub fn sample_u32(at: Address, value: &mut u32) -> bool {
    sample_read_u32(at, value) != 0
}

/// Two bytes at `at` into `bytes` by the guarded sample read; false when unreadable (bytes may be partly written).
pub fn sample_bytes(at: Address, bytes: &mut [u8; 2]) -> bool {
    sample_read_bytes2(at, bytes) != 0
}

/// Eight words at `at` into `words` (one read, as C's) by the guarded sample read; false when unreadable.
pub fn sample_words8(at: Address, words: &mut [u32; 8]) -> bool {
    sample_read_words8(at, words) != 0
}

/// 32 words at `at` into `words` (one read, as C's) by the guarded sample read; false when unreadable.
pub fn sample_words32(at: Address, words: &mut [u32; 32]) -> bool {
    sample_read_words32(at, words) != 0
}

/// The session runs (C's `stats.active`).
pub fn session_active() -> bool {
    stats_active() != 0
}

/// The actor number names a ship slot (registry's actor_number_is_ship).
pub fn actor_number_is_ship(actor: f64) -> bool {
    actor_number_is_ship_c(actor) != 0
}

x4::c_api! {
    module "determinism/physics/body" prefix x4body;
    functions {
        fn body_state(object: Address, which: c_uint, out: *mut c_char) -> c_int =
            flag(body_read::body_state(object, which, text_buffer(out)));
    }
    lua {
        lua_body = lua_export::body;
    }
    imports {
        fn sample_read_address(at: Address, value: &mut Address) -> c_int = "sample_read(at, value, 8)";
        fn sample_read_u64(at: Address, value: &mut u64) -> c_int = "sample_read(at, value, 8)";
        fn sample_read_u32(at: Address, value: &mut u32) -> c_int = "sample_read(at, value, 4)";
        fn sample_read_bytes2(at: Address, bytes: &mut [u8; 2]) -> c_int = "sample_read(at, bytes, 2)";
        fn sample_read_words8(at: Address, words: &mut [u32; 8]) -> c_int = "sample_read(at, words, 32)";
        fn sample_read_words32(at: Address, words: &mut [u32; 32]) -> c_int = "sample_read(at, words, 128)";
        fn stats_active() -> c_int = "stats.active != 0";
        fn ui_thread() -> c_uint = "ui_thread";
        fn actor_number_is_ship_c(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn actor_component(slot: c_uint) -> Address = "actor_components[slot]";
        fn actor_id(slot: c_uint) -> u64 = "actor_ids[slot]";
    }
}
