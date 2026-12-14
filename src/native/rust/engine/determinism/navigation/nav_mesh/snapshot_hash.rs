//! Hash the gather's written lanes only, excluding pointers, padding and each vector's W.
use x4::Address;
use x4::data::{nav_mesh_gather as gather, vector};

use super::x4_needs;

/// FNV-1a starts at this offset basis even when the transform was unreadable.
pub const BASIS: u64 = 0xcbf29ce484222325;

/// Fold one byte at a time in memory order.
fn fold(hash: u64, byte: u8) -> u64 {
    (hash ^ u64::from(byte)).wrapping_mul(0x100000001b3)
}

/// Fold the three written floats in each row of a diagnostic transform copy.
pub fn transform(matrix: &[u8; 64]) -> u64 {
    matrix.chunks_exact(16).flat_map(|row| row[..12].iter().copied()).fold(BASIS, fold)
}

/// Read the specified bytes unguarded, as the caller owns the active gather.
fn bytes(mut hash: u64, start: Address, count: usize) -> u64 {
    for i in 0..count {
        hash = fold(hash, start.offset(i).load_plain());
    }
    hash
}

/// Skip the unwritten fourth lane of each 16-byte vector.
fn xyz(mut hash: u64, start: Address, count: usize) -> u64 {
    for i in 0..count {
        hash = bytes(hash, start.offset(i * 16), 12);
    }
    hash
}

/// Visit only complete elements of one vector, stopping at a null start or reversed range.
fn entries(list: Address, stride: u32, mut consume: impl FnMut(Address)) {
    let begin = list.load_plain::<u64>();
    let end = list.offset(vector::END).load_plain::<u64>();
    let mut at = begin;
    while at != 0 && end >= begin && at.wrapping_add(u64::from(stride)) <= end {
        consume(Address::new(at as usize));
        at = at.wrapping_add(u64::from(stride));
    }
}

/// Start with the overall bounds, then visit the parts and finally any obstacles.
pub fn hash(list: Address, bounds: Address, obstacles: Address) -> u64 {
    let mut h = bytes(xyz(BASIS, bounds, 2), x4_needs::bounds_extra(bounds), 4);
    entries(list, gather::PART_SIZE, |part| {
        h = xyz(h, x4_needs::transform(part), 4);
        h = bytes(h, x4_needs::kind(part), 1);
        h = xyz(h, part.offset(gather::proposed::PART_BOUNDS), 2);
        h = bytes(h, part.offset(gather::proposed::PART_EXTRA), 4);
    });
    if !obstacles.is_null() {
        entries(obstacles, gather::proposed::OBSTACLE_SIZE, |obstacle| {
            h = bytes(xyz(h, obstacle, 6), x4_needs::obstacle_extra(obstacle), 4);
        });
    }
    h
}
