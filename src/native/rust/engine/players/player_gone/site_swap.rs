//! A site's rel32 swapped by one 16-byte compare-and-swap of its aligned block (C's pgone_cas).
use x4::Address;
use x4::patch::{self, PAGE_EXECUTE_READWRITE};

use super::site_read::site;

/// The aligned block one compare-and-swap writes.
const BLOCK: usize = 16;
/// The rel32's bytes.
const REL: usize = 4;

/// Site `i`'s rel32 from `expected` to `value`: false when the rel32 crosses its aligned block, the
/// protection cannot be raised, the rel32 does not hold `expected`, or the block changed under the swap.
pub fn swap(i: usize, expected: i32, value: i32) -> bool {
    // As C: the protection goes back (its answer ignored), the block flushed after every raised attempt.
    let at = site(i).value().wrapping_add(1);
    let block = Address::new(at & !(BLOCK - 1));
    let offset = at - block.value();
    if offset > BLOCK - REL {
        return false;
    }
    let Some(old) = patch::protect_code(block, BLOCK, PAGE_EXECUTE_READWRITE) else {
        return false;
    };
    let mut current = [0u8; BLOCK];
    let mut ok = block.read_into(&mut current) && current[offset..offset + REL] == expected.to_le_bytes();
    if ok {
        let mut desired = current;
        desired[offset..offset + REL].copy_from_slice(&value.to_le_bytes());
        ok = patch::cas_block(block, current, desired) == Some(current);
    }
    let _ = patch::protect_code(block, BLOCK, old);
    patch::flush_code(block, BLOCK);
    ok
}
