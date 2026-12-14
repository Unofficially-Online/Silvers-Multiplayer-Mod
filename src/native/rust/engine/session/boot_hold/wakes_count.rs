//! The queued wake requests in the director's two wake vectors: evidence only, the hold never depends on it.
use x4::Address;
use x4::c::Opaque;
use x4::data::ai_director;

use super::types::{POINTER_BYTES, UNREAD, WAKE_VECTOR_MOST};

/// Words of the two {begin, end, capacity} vectors, read in one guarded read.
const VECTOR_WORDS: usize = 6;

/// Wake requests queued in both vectors; UNREAD when the director is NULL or the vectors are unreadable or odd
/// (boot_hold_wakes).
pub fn wakes(director: Opaque) -> u64 {
    if director.is_null() {
        return UNREAD;
    }
    let Some(words) =
        Address::new(director.value()).offset(ai_director::WAKE_VECTORS).read::<[usize; VECTOR_WORDS]>()
    else {
        return UNREAD;
    };
    let mut n: u64 = 0;
    for vector in 0..2 {
        let (begin, end) = (words[vector * 3], words[vector * 3 + 1]);
        if end < begin
            || (end - begin) % POINTER_BYTES != 0
            || (end - begin) / POINTER_BYTES > WAKE_VECTOR_MOST
        {
            return UNREAD;
        }
        n += ((end - begin) / POINTER_BYTES) as u64;
    }
    n
}
