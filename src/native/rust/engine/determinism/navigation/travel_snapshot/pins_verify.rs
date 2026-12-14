//! The five arming pins and the original-byte view used by the world hash and request trace.
use x4::data::{navigation_agent, pathing_batch_job, pathing_manager};
use x4::{image, pin_ok};

use super::c_api;
use super::state::{PIN_BYTES, STATE};
use super::x4_needs::{DISP_BYTE, READ_WORD};

/// Require the travel decision, RunPass, job, allocation size and constructor tail in that order.
pub fn pins() -> bool {
    pin_ok(&navigation_agent::proposed::pin::TRAVEL_BLOCK)
        && pin_ok(&pathing_manager::proposed::pin::RUN_PASS_WHOLE)
        && pin_ok(&pathing_batch_job::proposed::function::RUN)
        && pin_ok(&navigation_agent::proposed::pin::ALLOCATION_SIZE_SITE)
        && pin_ok(&navigation_agent::proposed::pin::CONSTRUCTOR_TAIL)
}

/// Verify a bounded image copy with only the patched displacement byte put back.
pub fn unpatched(rva: u32, length: u32, verify: impl FnOnce(&[u8]) -> bool) -> bool {
    if length as usize > PIN_BYTES {
        return false;
    }
    STATE.original.with_mut(|storage| {
        let copy = &mut storage[..length as usize];
        if !image::address(rva).read_into(copy) {
            return false;
        }
        let byte = READ_WORD + DISP_BYTE as u32;
        if c_api::read_installed.get() != 0 && byte >= rva && byte < rva.wrapping_add(length) {
            copy[(byte - rva) as usize] = c_api::read_original.get().to_le_bytes()[DISP_BYTE];
        }
        verify(copy)
    })
}
