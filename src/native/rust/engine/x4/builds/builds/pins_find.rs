//! Preserve C pointer identity on misses and the order among equal pin keys.
use ::x4::Address;
use ::x4::state::CText;

use super::c_api;
use super::types::lower_bound;

/// Match a pin in the image by RVA, size and original hash.
pub fn at(rva: usize, length: u32, expected: CText) -> CText {
    if c_api::current() == 0 || expected.is_null() {
        return expected;
    }
    let pins = c_api::pins();
    let first = lower_bound(pins, |p| (p.rva as usize) < rva || (p.rva as usize == rva && p.length < length));
    for p in &pins[first..] {
        if p.rva as usize != rva || p.length != length {
            break;
        }
        if c_api::compare(p.sha900, expected) == 0 {
            return p.sha;
        }
    }
    expected
}

/// Match a pin over a private copy through the original-hash ordering.
pub fn copy(length: u32, expected: CText) -> CText {
    if c_api::current() == 0 || expected.is_null() {
        return expected;
    }
    let (pins, order) = c_api::ordered_pins();
    let index = lower_bound(order, |&i| {
        let p = &pins[usize::from(i)];
        let cmp = c_api::compare(p.sha900, expected);
        cmp < 0 || (cmp == 0 && p.length < length)
    });
    if let Some(&i) = order.get(index) {
        let p = &pins[usize::from(i)];
        if c_api::compare(p.sha900, expected) == 0 && p.length == length {
            return p.sha;
        }
    }
    expected
}

/// Compare bytes only for a matching location and length, returning the first matching replacement.
pub fn bytes(rva: usize, expected: Address, length: usize) -> Address {
    if c_api::current() == 0 || expected == Address::NULL {
        return expected;
    }
    for row in c_api::byte_rows() {
        if row.rva as usize == rva
            && row.length as usize == length
            && c_api::equal(row.bytes900, expected, length) != 0
        {
            return row.bytes;
        }
    }
    expected
}
