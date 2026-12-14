//! Where a call of the rule is, and its five bytes: X4's call of the rule, or ours to a trampoline
//! (C: dks_original and the bytes dks_install writes).
use x4::Address;
use x4::image::address;

use super::c_api;
use super::state::STATE;
use super::types::{CALL_BYTES, CALL_OPCODE, TRAMP};

/// Call `i`'s first byte in the running image (C's `X4P(dks_sites[i].rva)`).
pub fn call_at(i: usize) -> Address {
    address(c_api::site_rva(i))
}

/// `call rel32` at call `i` to `target` (the distance cut to 32 bits as C's cast).
fn call_to(i: usize, target: usize) -> [u8; CALL_BYTES] {
    let end = call_at(i).value() as i64 + CALL_BYTES as i64;
    let rel = (target as i64).wrapping_sub(end) as i32;
    let mut out = [CALL_OPCODE; CALL_BYTES];
    out[1..].copy_from_slice(&rel.to_le_bytes());
    out
}

/// Call `i` as X4 has it: to the rule.
pub fn original(i: usize) -> [u8; CALL_BYTES] {
    call_to(i, c_api::may_address().value())
}

/// Call `i` to its trampoline: the page's first, or its second for a pad search (page NULL: from 0, as C).
pub fn ours(i: usize) -> [u8; CALL_BYTES] {
    let page = STATE.page.get().and_then(|page| page.address_at(0)).map_or(0, |start| start.value());
    call_to(i, page.wrapping_add(c_api::site_pick(i) * TRAMP))
}
