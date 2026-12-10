//! The input object's context callback vector (begin and end words), searched for a callback by value.
use x4::Address;

use super::c_api::{callbacks_begin_at, callbacks_end_at};

/// The longest vector searched, in entries (C's `end - begin > 256` refuses).
const LIMIT_ENTRIES: usize = 256;

/// pnat_vector_find(input, value, &where): how often value stands in the vector, and where its last entry is (None
/// when it stands nowhere; C then leaves `*where` untouched).
pub fn find(input: Address, value: Address) -> (u32, Option<Address>) {
    if input.is_null() {
        return (0, None);
    }
    let Some(begin) = callbacks_begin_at(input).read::<usize>() else {
        return (0, None);
    };
    let Some(end) = callbacks_end_at(input).read::<usize>() else {
        return (0, None);
    };
    if begin == 0 || end < begin || (end - begin) / 8 > LIMIT_ENTRIES {
        return (0, None);
    }
    let mut found = 0u32;
    let mut last = None;
    let mut p = begin;
    while p < end {
        if Address::new(p).read::<usize>() == Some(value.value()) {
            found += 1;
            last = Some(Address::new(p));
        }
        p += 8;
    }
    (found, last)
}
