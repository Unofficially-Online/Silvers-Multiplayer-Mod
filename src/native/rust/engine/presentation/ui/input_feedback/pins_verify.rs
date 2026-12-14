//! The pins: the worker's head, its option and state tests, and each entry's call of it, in an image at `base`
//! (the running one, or a C test's stand-in).
use x4::data::input_feedback_manager;
use x4::{Address, image};

use super::c_api;
use super::types::{CALL_BYTES, CALL_REL32, ENTRY_CALL_COUNT, HEAD_SIZE, TEST_COUNT};

/// 1 when every pinned byte holds and each entry calls the worker (C: ifb_pins_at).
pub fn pins_at(base: Address) -> bool {
    let worker = input_feedback_manager::proposed::function::WORKER.rva;
    let mut bytes = [0u8; HEAD_SIZE];
    if base.is_null()
        || !image::address_in(base, worker).read_into(&mut bytes)
        || !c_api::head_matches(&bytes)
    {
        return false;
    }
    for test in 0..TEST_COUNT as u32 {
        // the table's lengths are 4 and 6 (types.h): never past the head's buffer
        let length = c_api::test_length(test) as usize;
        let read = &mut bytes[..length];
        if !image::address_in(base, c_api::test_rva(test)).read_into(read) || !c_api::test_matches(test, read)
        {
            return false;
        }
    }
    for entry in 0..ENTRY_CALL_COUNT as u32 {
        let call_site = c_api::entry_call(entry);
        let mut call = [0u8; CALL_BYTES];
        if !image::address_in(base, call_site).read_into(&mut call) || call[0] != CALL_REL32 {
            return false;
        }
        let rel = i32::from_le_bytes([call[1], call[2], call[3], call[4]]);
        if image::rel(call_site + CALL_BYTES as u32, rel) != worker {
            return false;
        }
    }
    true
}
