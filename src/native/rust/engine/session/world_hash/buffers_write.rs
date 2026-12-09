//! A domain's hash input grows by bytes the census made or read (C: world_hash_add, world_hash_read).
use x4::Address;
use x4::c::Reader;

use super::types::{DATA_BYTES, Data};

/// Append `bytes`; false (nothing written) when they do not fit (C: world_hash_add).
pub fn add(buffer: &mut Data, bytes: &[u8]) -> bool {
    let at = buffer.length as usize;
    if bytes.len() > DATA_BYTES - at {
        return false;
    }
    buffer.data[at..at + bytes.len()].copy_from_slice(bytes);
    buffer.length += bytes.len() as u32;
    true
}

/// Append `length` bytes read at `source` through the census reader; false when they do not fit or the read
/// fails (C: world_hash_read).
pub fn read(buffer: &mut Data, reader: Reader, source: Address, length: usize) -> bool {
    let at = buffer.length as usize;
    if length > DATA_BYTES - at || !reader.read_into(source, &mut buffer.data[at..at + length]) {
        return false;
    }
    buffer.length += length as u32;
    true
}
