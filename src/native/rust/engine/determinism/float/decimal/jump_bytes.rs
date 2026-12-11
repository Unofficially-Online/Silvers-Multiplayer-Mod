//! Where an entry and its stub are, the bytes of an entry holding our jump and the bytes of a stub
//! (C: pdec_patch_bytes, pdec_stub_bytes).
use x4::Address;
use x4::image::address;

use super::c_api;
use super::state::STATE;
use super::types::{INT3, JUMP_BYTES, JUMP_OPCODE, STUB, STUB_HEAD};

/// Entry `i`'s first byte in the running image (C's `X4P(pdec_sites[i].rva)`).
pub fn entry_at(i: usize) -> Address {
    address(c_api::site_rva(i))
}

/// The stub page's address, 0 when none.
pub fn page_address() -> usize {
    STATE.page.get().and_then(|page| page.address_at(0)).map_or(0, |start| start.value())
}

/// Entry `i` holding our jump: `jmp rel32` to stub i (the distance cut to 32 bits as C's cast).
pub fn patch_bytes(i: usize) -> [u8; JUMP_BYTES] {
    let stub = page_address().wrapping_add(STUB * i) as i64;
    let end = entry_at(i).value() as i64 + JUMP_BYTES as i64;
    let rel = stub.wrapping_sub(end) as i32;
    let mut out = [JUMP_OPCODE; JUMP_BYTES];
    out[1..].copy_from_slice(&rel.to_le_bytes());
    out
}

/// Stub `i`: `jmp [rip+0]`, reader i's address, two int3.
pub fn stub_bytes(i: usize) -> [u8; STUB] {
    let mut out = [INT3; STUB];
    out[..STUB_HEAD.len()].copy_from_slice(&STUB_HEAD);
    out[STUB_HEAD.len()..STUB_HEAD.len() + 8].copy_from_slice(&(c_api::site_target(i) as u64).to_le_bytes());
    out
}
