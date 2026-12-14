//! The pins: UpdateFlight's entry (the start of the tested hit-test path) and its scheduling block, hashed with
//! X4's jne at the site so the same check holds before the rewrite and after it (C's bullet_cadence_block_ok,
//! bullet_cadence_pins).
use x4::data::bullet;
use x4::{image, mem, require};

use super::types::*;

/// The scheduling block matches its pin with X4's jne at the site, which may hold X4's jne or our jmp (C's
/// bullet_cadence_block_ok).
pub fn block_verify() -> bool {
    let block = &bullet::proposed::pin::UPDATE_FLIGHT_SCHEDULE_BLOCK;
    let mut copy = [0u8; BLOCK_BYTES];
    if !image::address(block.rva).read_into(&mut copy) {
        return false;
    }
    let at = (bullet::proposed::site::UPDATE_FLIGHT_CADENCE_BRANCH_D50414.rva - block.rva) as usize;
    let site = u16::from_le_bytes([copy[at], copy[at + 1]]);
    if site != ORIGINAL && site != PATCHED {
        return false;
    }
    copy[at..at + 2].copy_from_slice(&ORIGINAL.to_le_bytes());
    mem::hash_ok(&copy, block.sha())
}

/// UpdateFlight's entry and its scheduling block are the ones the module was written for (C's
/// bullet_cadence_pins).
pub fn pins_verify() -> bool {
    require::pin_ok(&bullet::proposed::pin::UPDATE_FLIGHT_HEAD) && block_verify()
}
