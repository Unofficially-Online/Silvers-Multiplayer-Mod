//! Reads through the caller's reader, and X4's MSVC std::string (inline while its capacity is below 16, else behind
//! the pointer at +0; size +0x10, capacity +0x18) in the two forms the callers use (C's npc_string_with,
//! cue_string_with). Every read writes into its destination in place, as C's `read(at, &value, size)`: a failed
//! read leaves what the reader wrote.
use core::ffi::c_void;

use x4::Address;
use x4::data::std_string;
use x4::mem::Plain;

use super::types::ReadFn;

/// A string's capacity below this: its text is inline.
const INLINE_BELOW: u64 = 16;
/// A trace name's string with a capacity above this is refused (C's 1048576).
const NPC_CAPACITY_MAX: u64 = 1_048_576;

/// C's `read((void *)at, value, sizeof *value)`.
pub fn read_to<T: Plain>(read: ReadFn, at: usize, value: &mut T) -> bool {
    read(Address::new(at).as_c().cast_const().cast(), (value as *mut T).cast::<c_void>(), size_of::<T>()) != 0
}

/// C's `read((void *)at, items, count * sizeof *items)`.
pub fn read_slice<T: Plain>(read: ReadFn, at: usize, items: &mut [T]) -> bool {
    read(Address::new(at).as_c().cast_const().cast(), items.as_mut_ptr().cast::<c_void>(), size_of_val(items))
        != 0
}

/// The 8-byte word at `offset` of a string header.
fn word(header: &[u8; 32], offset: usize) -> u64 {
    let mut bytes = [0u8; 8];
    bytes.copy_from_slice(&header[offset..offset + 8]);
    u64::from_le_bytes(bytes)
}

/// A trace name: the string at `address` into `out` with its NUL; false when unreadable, empty, not shorter than
/// `out`, with a capacity under its size or above 1 MiB, or holding a NUL (C's npc_string_with).
pub fn npc_string(read: ReadFn, address: usize, out: &mut [u8]) -> bool {
    let mut header = [0u8; 32];
    if !read_to(read, address, &mut header) {
        return false;
    }
    let size = word(&header, std_string::SIZE);
    let capacity = word(&header, std_string::CAPACITY);
    if size == 0 || size >= out.len() as u64 || capacity < size || capacity > NPC_CAPACITY_MAX {
        return false;
    }
    let data = if capacity < INLINE_BELOW { address as u64 } else { word(&header, 0) };
    let size = size as usize;
    if data == 0 || !read_slice(read, data as usize, &mut out[..size]) {
        return false;
    }
    if out[..size].contains(&0) {
        return false;
    }
    out[size] = 0;
    true
}

/// A path name: the string at `at` into `out` with its NUL; its length, 0 empty, -1 unreadable or not shorter than
/// `out`; `size` the size its header holds (C's cue_string_with).
pub fn cue_string(read: ReadFn, at: usize, out: &mut [u8], size: &mut u64) -> i32 {
    let mut header = [0u8; 32];
    *size = 0;
    if let Some(first) = out.first_mut() {
        *first = 0;
    }
    if !read_to(read, at, &mut header) {
        return -1;
    }
    *size = word(&header, std_string::SIZE);
    let capacity = word(&header, std_string::CAPACITY);
    if *size == 0 {
        return 0;
    }
    if *size >= out.len() as u64 || capacity < *size {
        return -1;
    }
    let data = if capacity >= INLINE_BELOW { word(&header, 0) } else { at as u64 };
    let n = *size as usize;
    if data == 0 || !read_slice(read, data as usize, &mut out[..n]) {
        return -1;
    }
    out[n] = 0;
    n as i32
}
