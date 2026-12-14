//! Who owns a cue: the claims table by runtime ID, a cue's nearest owned ancestor, a named script last.
use x4::Address;
use x4::data::cue;

use super::c_api::{self, sample_u64};
use super::scripts_find;
use super::state::STATE;
use super::types::{DEPTH, SLOT_MASK};

/// The slot that claimed this cue ID, 0 none (mpp_owner_of).
pub fn owner_of(cue_id: u64) -> u32 {
    let count = STATE.count.get() as usize;
    (0..count)
        .map(|i| STATE.owners.at(i))
        .find(|claim| claim.cue == cue_id)
        .map_or(0, |claim| claim.slot & SLOT_MASK)
}

/// The address of X4's MD cue vtable (C's `X4P(SCRIPT_RNG_CUE_VT)`).
pub fn cue_vtable() -> u64 {
    x4::image::address(cue::global::VTABLE.rva).value() as u64
}

/// The object at `at` is an MD cue: its first word reads as the cue vtable (sample_read).
pub fn is_cue_at(at: Address) -> bool {
    !at.is_null() && sample_u64(at) == Some(cue_vtable())
}

/// The slot owning this MD cue: the cue or its nearest owned ancestor (up to DEPTH), else a named script's slot;
/// 0 none, not a cue or unreadable (mpp_slot_of).
pub fn slot_of(cue_at: Address) -> u32 {
    if !is_cue_at(cue_at) {
        return 0;
    }
    let mut at = cue_at;
    let mut up = 0;
    while !at.is_null() && up < DEPTH {
        let Some(id) = sample_u64(at.offset(cue::ID)) else {
            return 0;
        };
        let k = if id != 0 { owner_of(id) } else { 0 };
        if k != 0 {
            return k;
        }
        let Some(parent) = sample_u64(at.offset(cue::PARENT)) else {
            return 0;
        };
        at = Address::new(parent as usize);
        up += 1;
    }
    if STATE.first_count.get() != 0 { scripts_find::script_first(cue_at).0 as u32 } else { 0 }
}

/// The cue's static definition: its own when the cue is static or the read fails (C's def fallback).
pub fn definition_of(cue_at: Address) -> Address {
    match sample_u64(cue_at.offset(cue::DEFINITION)) {
        Some(def) if def != 0 => Address::new(def as usize),
        _ => cue_at,
    }
}

/// The cue's MD script object through its definition; None when unreadable, 0 when there is none.
pub fn script_of(cue_at: Address) -> Option<u64> {
    sample_u64(definition_of(cue_at).offset(cue::MD_SCRIPT))
}

/// The cue's script name into `name` (cue_string_with of the script's name string): its length, <= 0 none.
pub fn script_name(script: u64, name: &mut [u8]) -> i32 {
    c_api::cue_string_at((script as usize).wrapping_add(x4::data::script::MD_SCRIPT_NAME), name)
}
