//! The bytes portable math writes: an entry's jump to its stub, and a stub's jump on to the library
//! (C: pmath_patch_bytes, pmath_stub_bytes).
use x4::Address;
use x4::image::address;

use super::c_api;
use super::state::STATE;
use super::types::{INT3, JUMP_BYTES, JUMP_OPCODE, STUB, STUB_JUMP};

/// Entry `i`'s first byte in the running image (C's X4P of its RVA).
pub fn entry_at(i: usize) -> Address {
    address(c_api::site_rva(i))
}

/// Entry `i`'s stub on the page.
pub fn stub_at(i: usize) -> Address {
    STATE.page.get().offset(i * STUB)
}

/// Entry `i`'s `jmp rel32` to its stub (the displacement cut to 32 bits, as C's cast).
pub fn patch_bytes(i: usize) -> [u8; JUMP_BYTES] {
    let end = entry_at(i).value() as i64 + JUMP_BYTES as i64;
    let rel = (stub_at(i).value() as i64).wrapping_sub(end) as i32;
    let mut out = [0u8; JUMP_BYTES];
    out[0] = JUMP_OPCODE;
    out[1..].copy_from_slice(&rel.to_le_bytes());
    out
}

/// Entry `i`'s stub: `jmp [rip+0]`, the replacement's address, two int3.
pub fn stub_bytes(i: usize) -> [u8; STUB] {
    let mut out = [INT3; STUB];
    out[..STUB_JUMP.len()].copy_from_slice(&STUB_JUMP);
    out[STUB_JUMP.len()..STUB_JUMP.len() + 8].copy_from_slice(&(c_api::site_target(i) as u64).to_le_bytes());
    out
}
