//! The experiment's key of a named execution: the cue text's FNV-1a hash mixed with the program shape and
//! position, found or placed in the open-addressed key table; a key that collides with another execution's is
//! refused (C's npc_exec_key_for).
use core::ffi::c_char;

use super::c_api;
use super::state::STATE;
use super::types::{CUE_TEXT, ExecKey, FNV_OFFSET, FNV_PRIME, KEYS};

/// The cue's bytes up to its terminating zero.
fn text_of(cue: &[c_char; CUE_TEXT]) -> &[c_char] {
    let end = cue.iter().position(|&byte| byte == 0).unwrap_or(CUE_TEXT);
    &cue[..end]
}

/// C's strcpy of a cue: its bytes up to and with the first 0; the bytes after it stay.
pub fn cue_copy(to: &mut [c_char; CUE_TEXT], from: &[c_char; CUE_TEXT]) {
    for (place, &byte) in to.iter_mut().zip(from.iter()) {
        *place = byte;
        if byte == 0 {
            break;
        }
    }
}

/// The key of (`cue`, `program`, `pc`): 0 is no key.
fn key_compute(cue: &[c_char; CUE_TEXT], program: u64, pc: u64) -> u64 {
    let mut key = FNV_OFFSET;
    for &byte in text_of(cue) {
        key = (key ^ u64::from(byte as u8)).wrapping_mul(FNV_PRIME);
    }
    key = c_api::lockstep_mix(key ^ program);
    c_api::lockstep_mix(key ^ pc)
}

/// The table index of the execution's key, placed in the first free entry from its home; None for a zero key, a
/// full table or a key another execution holds.
pub fn key_find(cue: &[c_char; CUE_TEXT], program: u64, pc: u64) -> Option<usize> {
    let key = key_compute(cue, program, pc);
    if key == 0 {
        return None;
    }
    let first = (key % KEYS as u64) as usize;
    for n in 0..KEYS {
        let index = (first + n) % KEYS;
        let mut entry = STATE.keys.at(index);
        if entry.key == 0 {
            entry.key = key;
            entry.program = program;
            entry.pc = pc;
            cue_copy(&mut entry.cue, cue);
            STATE.keys.set_at(index, entry);
            return Some(index);
        }
        if entry.key == key {
            return same_execution(&entry, cue, program, pc).then_some(index);
        }
    }
    None
}

/// The key entry belongs to this execution (C's program, pc and strcmp checks).
fn same_execution(entry: &ExecKey, cue: &[c_char; CUE_TEXT], program: u64, pc: u64) -> bool {
    entry.program == program && entry.pc == pc && text_of(&entry.cue) == text_of(cue)
}
