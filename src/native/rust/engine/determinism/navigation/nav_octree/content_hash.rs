//! A diagnostic digest of the octree's live header, depth and packed cell array.
use x4::Address;
use x4::data::nav_octree::{CENTER, proposed};

use super::types::CHUNK_BYTES;
use super::{c_api as c, x4_needs};

/// Reject an implausibly large cell vector before publishing its length.
const MAX_BYTES: usize = 64 << 20;
/// Header length including the separately read depth byte.
const HEADER: usize = proposed::HASHED_HEADER_SIZE as usize;

/// Continue the bytewise FNV-1a digest.
fn feed(mut hash: u64, bytes: &[u8]) -> u64 {
    for &byte in bytes {
        hash = (hash ^ u64::from(byte)).wrapping_mul(0x100_0000_01b3);
    }
    hash
}

/// Preserve the cell count if a later chunk read fails.
fn compute(octree: Address, set_cells: impl FnOnce(u64)) -> Option<u64> {
    let mut header = [0; HEADER];
    c::read_bytes(octree.offset(CENTER), &mut header[..HEADER - 1])?;
    c::read_bytes(octree.offset(proposed::DEPTH), &mut header[HEADER - 1..])?;
    let begin = Address::new(c::count(octree.offset(proposed::CELLS))? as usize);
    let end = c::count(octree.offset(proposed::CELLS_END))? as usize;
    let bytes = end.checked_sub(begin.value())?;
    let mut hash = feed(0xcbf2_9ce4_8422_2325, &header);
    if bytes > MAX_BYTES {
        return None;
    }
    set_cells(x4_needs::cell_count(bytes));
    for offset in (0..bytes).step_by(CHUNK_BYTES) {
        let size = (bytes - offset).min(CHUNK_BYTES);
        hash = c::with_chunk(begin.offset(offset), size, |chunk| feed(hash, chunk))?;
    }
    Some(hash | 1)
}

/// Zero is reserved for a failed read or an invalid vector.
pub fn digest(octree: Address, mut set_cells: impl FnMut(u64)) -> u64 {
    set_cells(0);
    compute(octree, set_cells).unwrap_or(0)
}
