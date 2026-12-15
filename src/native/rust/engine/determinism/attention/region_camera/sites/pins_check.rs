//! Restore this module's instructions in a copy before verifying each pinned code range.
use x4::{Cell, image, mem};

use super::super::c_api;
use super::super::types::{CALLS, JUMPS, PIN_COUNT, SITES};
use super::super::x4_needs::{CALL_SITES, JUMP_SITES, LOADS, PINS};
use super::forms_read;

/// Shared work area for the serial arm and check turns, with the original pin size limit.
static COPY: Cell<[u8; 0x700]> = Cell::new([0; 0x700]);

/// The pin must contain the whole instruction, including its opcode.
fn offset(rva: u32, size: u32, at: u32, width: u32) -> Option<usize> {
    if at < rva || at.wrapping_add(width) > rva.wrapping_add(size) {
        return None;
    }
    Some((at - rva) as usize)
}

/// Restore in place, leaving earlier changes visible if a later instruction is foreign.
pub fn original(rva: u32, copy: &mut [u8]) -> bool {
    let size = copy.len() as u32;
    for i in 0..SITES as u32 {
        let site = LOADS.at(i as usize);
        if let Some(start) = offset(rva, size, site.rva, 7) {
            if forms_read::site_state(i) < 0 {
                return false;
            }
            copy[start..start + 7].copy_from_slice(&forms_read::original(i));
        }
    }
    for i in 0..CALLS {
        let call = CALL_SITES.at(i as usize);
        if let Some(start) = offset(rva, size, call.rva, 5) {
            if forms_read::call_state(i) < 0 {
                return false;
            }
            let distance = forms_read::rel_to(call.rva, image::address(call.target));
            copy[start + 1..start + 5].copy_from_slice(&distance.to_ne_bytes());
        }
    }
    for i in 0..JUMPS {
        let jump = JUMP_SITES.at(i as usize);
        if let Some(start) = offset(rva, size, jump.rva, 7) {
            if forms_read::jump_state(i) < 0 {
                return false;
            }
            copy[start..start + 7].copy_from_slice(&forms_read::jump_original(i));
        }
    }
    // X4MP_LOAD_TRAFFIC_ONCE's word.
    super::super::load_traffic::original(rva, copy)
}

/// Read, restore both the camera and highway player instructions, then check the exact digest.
fn verify(groups: u32, work: &mut [u8]) -> bool {
    for i in 0..PIN_COUNT {
        let pin = PINS.at(i);
        if groups & (1 << pin.group) == 0 {
            continue;
        }
        let Some(bytes) = work.get_mut(..pin.size as usize) else {
            return false;
        };
        if !image::address(pin.rva).read_into(bytes) || !original(pin.rva, bytes) {
            return false;
        }
        c_api::restore_highway(pin.rva, bytes);
        if !mem::hash_ok_c(bytes, pin.sha.as_ptr()) {
            return false;
        }
    }
    true
}

/// Stop at the first pin that fails for the selected groups.
pub fn pins_ok(groups: u32) -> i32 {
    i32::from(COPY.with_mut(|work| verify(groups, work)))
}
