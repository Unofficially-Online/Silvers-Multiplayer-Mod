//! Where a window and its trampoline are, and the bytes of a window holding our jump (C: xrcp_patch_bytes).
use x4::Address;
use x4::image::address;

use super::c_api;
use super::state::STATE;
use super::types::{CONSTANTS, INT3, JUMP_BYTES, JUMP_OPCODE, MAX_WINDOW, SLOT};

/// Window `i`'s first byte in the running image (C's `X4P(w->rva)`).
pub fn window_at(i: usize) -> Address {
    address(c_api::window_rva(i))
}

/// Window `i`'s trampoline in the region.
pub fn trampoline_at(i: usize) -> Address {
    STATE.region.get().offset(CONSTANTS + i * SLOT)
}

/// Window `i` holding our jump: `jmp rel32` to its trampoline (the distance cut to 32 bits as C's cast), int3 after.
pub fn patch_bytes(i: usize) -> [u8; MAX_WINDOW] {
    let end = window_at(i).value() as i64 + JUMP_BYTES as i64;
    let rel = (trampoline_at(i).value() as i64).wrapping_sub(end) as i32;
    let mut out = [INT3; MAX_WINDOW];
    out[0] = JUMP_OPCODE;
    out[1..JUMP_BYTES].copy_from_slice(&rel.to_le_bytes());
    out
}
