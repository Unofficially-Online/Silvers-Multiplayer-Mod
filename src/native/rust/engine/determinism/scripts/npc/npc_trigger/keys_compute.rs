//! The keys' pieces: a text's FNV-1a hash, the fold of a field list through lockstep_mix, the fixture's actors
//! and C's string copy and compare on the rows' char arrays (C's npc_trigger_text, npc_trigger_fold,
//! npc_trigger_actor, strcpy, strcmp).
use core::ffi::c_char;

use super::c_api;
use super::types::{FIXTURE_ACTORS, FNV_OFFSET, FNV_PRIME};

/// The bytes before the first 0 (all of them without one).
fn text(bytes: &[u8]) -> impl Iterator<Item = u8> + '_ {
    bytes.iter().copied().take_while(|&byte| byte != 0)
}

/// A char array's bytes before its first 0.
fn chars(array: &[c_char]) -> impl Iterator<Item = u8> + '_ {
    array.iter().map(|&c| c as u8).take_while(|&byte| byte != 0)
}

/// FNV-1a over the bytes before the first 0 (C's npc_trigger_text).
pub fn text_hash(bytes: &[u8]) -> u64 {
    text(bytes).fold(FNV_OFFSET, |h, byte| (h ^ u64::from(byte)).wrapping_mul(FNV_PRIME))
}

/// FNV-1a of a char array's text (C's npc_trigger_text of a row's or a local's array).
pub fn chars_hash(array: &[c_char]) -> u64 {
    chars(array).fold(FNV_OFFSET, |h, byte| (h ^ u64::from(byte)).wrapping_mul(FNV_PRIME))
}

/// The fields folded in order from `seed`: lockstep_mix(h ^ field) each (C's npc_trigger_fold loop).
pub fn fold_all(seed: u64, fields: &[u64]) -> u64 {
    fields.iter().fold(seed, |h, &field| c_api::lockstep_mix(h ^ field))
}

/// The fixed fixture's actors only: a dynamic slot is never hashed (C's npc_trigger_actor).
pub fn fixture_actor(actor: u32) -> u64 {
    if (1..=FIXTURE_ACTORS).contains(&actor) { u64::from(actor) } else { 0 }
}

/// C's strcpy into an array: the text's bytes and the 0 after them; the array's bytes after that stay.
pub fn text_copy(to: &mut [c_char], from: &[u8]) {
    let mut places = to.iter_mut();
    for (place, byte) in places.by_ref().zip(text(from)) {
        *place = byte as c_char;
    }
    if let Some(end) = places.next() {
        *end = 0;
    }
}

/// C's strcpy between char arrays.
pub fn chars_copy(to: &mut [c_char], from: &[c_char]) {
    let mut places = to.iter_mut();
    for (place, byte) in places.by_ref().zip(chars(from)) {
        *place = byte as c_char;
    }
    if let Some(end) = places.next() {
        *end = 0;
    }
}

/// C's `!strcmp(array, text)`.
pub fn same_text(array: &[c_char], bytes: &[u8]) -> bool {
    chars(array).eq(text(bytes))
}
