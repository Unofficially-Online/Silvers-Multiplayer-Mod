//! Access to the C unit's counters, stage names and fixed work areas.
use core::ffi::CStr;

use x4::c::{CVar, refer};
use x4::{CText, Cell};

use super::c_api as c;
use super::types::PRIME;

/// Change the last reported stage and return the outcome of the operation.
pub fn stage(name: &'static CStr, ok: bool) -> bool {
    c::set_stage(CText::of(name));
    ok
}

/// Add to an unsigned counter, including through zero.
pub fn add(counter: &CVar<u64>, delta: u64) {
    counter.set(counter.get().wrapping_add(delta));
}

/// A C table has static storage. Borrow its elements in place without copying the array.
pub fn table<T: Copy, const N: usize>(var: &'static CVar<[T; N]>) -> &'static Cell<[T; N]> {
    refer(var.as_ptr().cast::<Cell<[T; N]>>()).expect("Gravidar scratch table")
}

/// Continue an FNV-1a digest with the little-endian bytes of one word.
pub fn hash_word(hash: u64, word: u64) -> u64 {
    word.to_le_bytes().iter().fold(hash, |h, &byte| (h ^ u64::from(byte)).wrapping_mul(PRIME))
}
